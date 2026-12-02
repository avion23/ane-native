# Contributing

Thank you for your interest in contributing to ane-native.

## Reporting issues

Before opening an issue, please search the existing issues to avoid duplicates. When reporting a bug, include:

- A clear description of the problem
- Steps to reproduce it, ideally a small graph or MIL program
- The expected and actual behavior
- Your chip, macOS version and build, and compiler version
- Any relevant logs or error messages

Never include credentials, access tokens, or other sensitive information.

## Discuss changes first

Before you start work on a new feature, operator, or behavior change, please [open an issue](https://github.com/paoloanzn/ane-native/issues) that describes it, so we can agree on the approach first. Small fixes to typos or documentation can go straight to a pull request.

## Development setup

ane-native requires an Apple silicon Mac, Apple Command Line Tools, and CMake 3.21 or later.

```sh
git clone https://github.com/paoloanzn/ane-native.git
cd ane-native
CC=/usr/bin/clang CXX=/usr/bin/clang++ cmake -S . -B build/check -DCMAKE_BUILD_TYPE=Release
cmake --build build/check
```

See [Build and test the SDK](docs/development.md) for the build options.

## Making changes

1. Fork the repository and create a branch from the default branch.
2. Keep changes focused and avoid unrelated refactoring.
3. Follow the style of the surrounding code.
4. Add or update tests when behavior changes.
5. Run the checks on your Mac:

   ```sh
   ctest --test-dir build/check --output-on-failure   # unit, integration, and example tests
   ./release.sh --check                                 # fresh build, tests, and installed consumers
   ```

   CI runs only `./release.sh --check-package` on a GitHub-hosted Mac. It checks packaging and the offline tests, not inference on the Neural Engine, so the on-device results from your Mac matter.

## Pull requests

When opening a pull request:

- Use a clear, descriptive title.
- Explain what changed and why.
- Link the related issue.
- Describe how the change was tested, including your chip and macOS version.
- Keep each pull request limited to one logical change.
- Ensure the project builds without warnings and all tests pass.

> [!NOTE]
> Please do not submit AI-generated pull request descriptions or diffs without reviewing them carefully. Contributors are responsible for understanding and validating everything they submit.

By submitting a contribution, you agree that it will be licensed under the repository's [BSD 3-Clause License](LICENSE).
