#include "decoder.hpp"
#include "encoder.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
constexpr char usage[] =
    "usage: ane_whistle --model DIR [--lang en|de|fr|es|it|nl|pl|auto] [--runs N] [--out FILE]\n"
    "                   [--check REFDIR [--min-cosine C]] CLIP.wav...\n"
    "  Transcribes mono 16 kHz clips of 10 ms to 30 s: the encoder runs on the Neural Engine from\n"
    "  DIR/encoder.mil and DIR/weight.bin, in the shortest of its length buckets that holds the clip, the\n"
    "  greedy decoder on the CPU from DIR/decoder.bin and DIR/vocab.bin, all written by\n"
    "  samples/whistle/export.py. --lang auto (default) detects the language.\n"
    "  --out writes the [frames][512] float32 encoder states for a single clip.\n"
    "  --check compares against REFDIR/<clip>.features.f32 (every frame cosine >= 0.999) and\n"
    "  <clip>.encoder.f32 (median frame cosine >= 0.9995, every frame >= C, default 0.999), decodes\n"
    "  the reference encoder states and requires <clip>.tokens.i32 exactly (bar a near-tie) and\n"
    "  <clip>.logits.f32 closely, reports any probe outputs with a matching <clip>.<name>.f32, and\n"
    "  fails on a mismatch.\n";

struct Options {
    std::string model, out, check;
    size_t runs = 1;
    double min_cosine = 0.999;
    whistle::Language language = whistle::Language::detect;
    std::vector<std::string> clips;
};

whistle::Language language(const std::string &code) {
    if (code == "auto")
        return whistle::Language::detect;
    const auto &codes = whistle::language_codes;
    const auto at = std::find(codes.begin(), codes.end(), code);
    if (at == codes.end())
        throw std::invalid_argument("--lang expects en, de, fr, es, it, nl, pl or auto");
    return whistle::Language(at - codes.begin());
}

size_t count(const std::string &s) {
    size_t end = 0;
    const auto n = s.empty() || s[0] == '-' ? 0 : std::stoul(s, &end);
    if (end != s.size() || !n || n > 100000)
        throw std::invalid_argument("--runs expects 1 to 100000");
    return n;
}

Options parse(int argc, char **argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&] {
            if (i + 1 >= argc)
                throw std::invalid_argument(a + " needs a value");
            return std::string(argv[++i]);
        };
        if (a == "--model")
            o.model = value();
        else if (a == "--out")
            o.out = value();
        else if (a == "--check")
            o.check = value();
        else if (a == "--lang")
            o.language = language(value());
        else if (a == "--runs")
            o.runs = count(value());
        else if (a == "--min-cosine")
            o.min_cosine = std::stod(value());
        else if (a == "--help" || a == "-h")
            throw std::invalid_argument(usage);
        else if (a.rfind("--", 0) == 0)
            throw std::invalid_argument("unknown option " + a);
        else
            o.clips.push_back(a);
    }
    if (o.model.empty() || o.clips.empty() || !o.runs || (!o.out.empty() && o.clips.size() != 1))
        throw std::invalid_argument(usage);
    return o;
}

std::string stem(const std::string &path) {
    const auto base = path.substr(path.find_last_of('/') + 1);
    return base.substr(0, base.rfind('.'));
}

template <class T = float> std::vector<T> load(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(file), {}};
    std::vector<T> v(bytes.size() / sizeof(T));
    std::memcpy(v.data(), bytes.data(), v.size() * sizeof(T));
    return v;
}

size_t mismatch(const std::vector<int32_t> &a, const std::vector<int32_t> &b) {
    return size_t(std::mismatch(a.begin(), a.end(), b.begin(), b.end()).first - a.begin());
}

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

struct Match {
    double max_abs = 0, min_cos = 1, median_cos = 1;
    bool finite = true;
};

// Per-row cosine similarity and the largest absolute error of [rows][cols] got against ref.
Match compare(const float *got, const float *ref, size_t rows, size_t cols) {
    Match m;
    std::vector<double> cos(rows);
    for (size_t r = 0; r < rows; ++r) {
        double dot = 0, gg = 0, rr = 0;
        for (size_t c = 0; c < cols; ++c) {
            const double g = got[r * cols + c], f = ref[r * cols + c];
            m.finite = m.finite && std::isfinite(g) && std::isfinite(f);
            m.max_abs = std::max(m.max_abs, std::abs(g - f));
            dot += g * f, gg += g * g, rr += f * f;
        }
        cos[r] = gg == 0 && rr == 0 ? 1 : dot / std::max(std::sqrt(gg * rr), 1e-30);
    }
    if (rows)
        m.min_cos = *std::min_element(cos.begin(), cos.end()), m.median_cos = median(cos);
    return m;
}

// Frames [valid][mels] of a [mels][frames] log-mel.
std::vector<float> by_frame(const float *mel, size_t valid) {
    std::vector<float> all(whistle::frames * whistle::mels);
    vDSP_mtrans(mel, 1, all.data(), 1, whistle::frames, whistle::mels);
    all.resize(valid * whistle::mels);
    return all;
}

bool check(whistle::Encoder &encoder, whistle::Decoder &decoder, const Options &o, const std::string &clip,
           const float *mel, size_t valid, const float *embeddings, size_t frames, const std::vector<int32_t> &tokens) {
    const auto base = o.check + "/" + stem(clip);
    const auto features = load(base + ".features.f32"), reference = load(base + ".encoder.f32");
    if (features.size() != whistle::mels * whistle::frames || reference.size() != frames * whistle::dim) {
        std::printf("  check: missing or mis-sized references at %s.*.f32\n", base.c_str());
        return false;
    }
    // FP32 log-mel against the FP64 reference differs most in near-silent bins, so features are held to a per-frame
    // cosine; the FP16 encoder to a median and a minimum frame cosine, which a wrong or misplaced frame fails.
    const auto f = compare(by_frame(mel, valid).data(), by_frame(features.data(), valid).data(), valid, whistle::mels);
    const auto e = compare(embeddings, reference.data(), frames, whistle::dim);
    bool ok = f.finite && f.min_cos >= 0.999 && e.finite && e.median_cos >= 0.9995 && e.min_cos >= o.min_cosine;
    std::printf("  check: features min frame cosine %.6f, max|err| %.2e; encoder frame cosine median %.6f min %.6f, "
                "max|err| %.4f%s -> %s\n",
                f.min_cos, f.max_abs, e.median_cos, e.min_cos, e.max_abs, f.finite && e.finite ? "" : ", NON-FINITE",
                ok ? "ok" : "FAIL");
    const auto ref_tokens = load<int32_t>(base + ".tokens.i32");
    const auto ref_logits = load(base + ".logits.f32");
    if (ref_tokens.size() < 3 || ref_logits.size() != (ref_tokens.size() - 1) * whistle::vocab) {
        std::printf("  check: missing or mis-sized references at %s.{tokens.i32,logits.f32}\n", base.c_str());
        return false;
    }
    std::vector<float> logits((decoder.max_tokens() - 1) * whistle::vocab);
    const auto t = decoder.decode(reference.data(), frames, o.language, logits.data());
    const auto at = mismatch(t.tokens, ref_tokens), steps = std::min({at, t.tokens.size() - 1, ref_tokens.size() - 1});
    const bool same = at == t.tokens.size() && at == ref_tokens.size(),
               split = at < t.tokens.size() && at < ref_tokens.size();
    // Greedy decoding is ill-posed at a near-tie, which FP16 weights may resolve the other way. The first differing
    // token passes if the reference ranks it within 1e-3 of the step's largest logit magnitude below its own pick and
    // every step up to it matches closely; the steps after it decode a different prefix and are not compared.
    float margin = 0, scale = 0;
    if (split) {
        const float *row = ref_logits.data() + (at - 1) * whistle::vocab;
        margin = row[ref_tokens[at]] - row[t.tokens[at]];
        vDSP_maxmgv(row, 1, &scale, whistle::vocab);
    }
    const bool tie = split && std::abs(margin) <= 1e-3f * scale;
    const auto d = compare(logits.data(), ref_logits.data(), steps, whistle::vocab);
    const bool decoded = (same || tie) && d.finite && d.min_cos >= 0.99999;
    if (same)
        std::printf("  check: decoder on reference states: %zu tokens identical", ref_tokens.size());
    else if (tie)
        std::printf("  check: decoder on reference states: %zu of %zu tokens identical, then a near-tie (reference "
                    "margin %.2e, largest logit %.3g)",
                    at, ref_tokens.size(), double(margin), double(scale));
    else
        std::printf("  check: decoder on reference states: tokens DIFFER at %zu of %zu (reference) and %zu (decoded)",
                    at, ref_tokens.size(), t.tokens.size());
    std::printf("; logits max|err| %.2e, min step cosine %.8f over %zu steps%s -> %s\n", d.max_abs, d.min_cos, steps,
                d.finite ? "" : ", NON-FINITE", decoded ? "ok" : "FAIL");
    const auto ane = mismatch(tokens, ref_tokens);
    if (ane == tokens.size() && ane == ref_tokens.size())
        std::printf("  check: decoder on ANE states: tokens identical to the reference\n");
    else
        std::printf("  check: decoder on ANE states: tokens diverge from the reference at %zu (FP16 encoder)\n", ane);
    ok = ok && decoded;
    auto &s = encoder.session();
    for (size_t i = 0; i < s.count(ANE_OUTPUT); ++i) {
        const auto &t = s.info(ANE_OUTPUT, i);
        const std::string name(t.name, std::strcspn(t.name, "@"));
        const auto probe = name == "encoder" ? std::vector<float>{} : load(base + "." + name + ".f32");
        if (probe.size() != t.elements)
            continue;
        std::vector<float> got(t.elements);
        s.read(i, got.data(), got.size());
        const auto p = compare(got.data(), probe.data(), 1, got.size());
        std::printf("  probe %s: max|err| %.4g, cosine %.6f\n", name.c_str(), p.max_abs, p.min_cos);
    }
    return ok;
}
} // namespace

int main(int argc, char **argv) try {
    const auto o = parse(argc, argv);
    std::vector<std::vector<float>> clips;
    for (const auto &path : o.clips) {
        clips.push_back(whistle::read_wav(path));
        const auto n = clips.back().size();
        if (n < whistle::hop || n > whistle::max_samples)
            throw std::invalid_argument(path + ": expected 160 to 480000 samples (10 ms to 30 s), got " +
                                        std::to_string(n));
    }
    whistle::Encoder encoder(o.model);
    const auto t = std::chrono::steady_clock::now();
    whistle::Decoder decoder(o.model);
    const double decoder_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
    if (decoder.dim() != whistle::dim || decoder.frames() < encoder.capacity())
        throw std::runtime_error(o.model + ": decoder.bin does not match the encoder's width or frame count");
    std::printf("compile %.1f ms, load %.1f ms, decoder load %.1f ms; encoder buckets of",
                encoder.setup().compile_ns / 1e6, encoder.setup().load_ns / 1e6, decoder_ms);
    for (const auto &b : encoder.buckets())
        std::printf(" %zu", b.capacity);
    std::printf(" frames\n");
    whistle::Frontend frontend;
    std::vector<float> mel(whistle::mels * whistle::frames), embeddings(encoder.capacity() * whistle::dim),
        first(embeddings.size());
    std::vector<double> front_ms(o.runs), ane_ms(o.runs), decode_ms(o.runs);
    bool ok = true;
    for (size_t c = 0; c < clips.size(); ++c) {
        const auto &samples = clips[c];
        size_t valid = 0, frames = 0;
        bool deterministic = true;
        whistle::Transcript transcript;
        for (size_t r = 0; r < o.runs; ++r) {
            const auto t0 = std::chrono::steady_clock::now();
            valid = frontend(samples.data(), samples.size(), mel.data());
            const auto t1 = std::chrono::steady_clock::now();
            frames = encoder(mel.data(), valid, embeddings.data());
            const auto t2 = std::chrono::steady_clock::now();
            auto t = decoder.decode(embeddings.data(), frames, o.language);
            const auto t3 = std::chrono::steady_clock::now();
            front_ms[r] = std::chrono::duration<double, std::milli>(t1 - t0).count();
            ane_ms[r] = std::chrono::duration<double, std::milli>(t2 - t1).count();
            decode_ms[r] = std::chrono::duration<double, std::milli>(t3 - t2).count();
            if (!r)
                std::copy_n(embeddings.begin(), frames * whistle::dim, first.begin());
            else
                deterministic = deterministic && t.tokens == transcript.tokens &&
                                !std::memcmp(first.data(), embeddings.data(), frames * whistle::dim * sizeof(float));
            transcript = std::move(t);
        }
        const double seconds = double(samples.size()) / whistle::rate, f = median(front_ms), a = median(ane_ms),
                     d = median(decode_ms);
        std::printf("%s: %.3f s -> %zu of %zu frames -> %zu tokens; median of %zu: frontend %.2f ms, ANE %.2f ms, "
                    "decoder %.2f ms, RTF %.5f%s\n",
                    o.clips[c].c_str(), seconds, frames, encoder.bucket().capacity, transcript.tokens.size(), o.runs,
                    f, a, d, (f + a + d) / 1e3 / seconds, deterministic ? "" : ", NONDETERMINISTIC");
        std::printf("  [%s] %s\n", whistle::language_codes[size_t(transcript.language)].data(),
                    transcript.text.c_str());
        ok = ok && deterministic;
        if (!o.check.empty() &&
            !check(encoder, decoder, o, o.clips[c], mel.data(), valid, embeddings.data(), frames, transcript.tokens))
            ok = false;
        if (!o.out.empty()) {
            std::ofstream file(o.out, std::ios::binary);
            file.write(reinterpret_cast<const char *>(embeddings.data()),
                       std::streamsize(frames * whistle::dim * sizeof(float)));
            if (!file)
                throw std::runtime_error(o.out + ": write failed");
        }
    }
    return ok ? 0 : 1;
} catch (const std::exception &error) {
    std::fprintf(stderr, "ane_whistle: %s\n", error.what());
    return 1;
}
