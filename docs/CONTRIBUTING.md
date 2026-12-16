# Contributing to PySmartIndent

## How to Contribute

### Bug Reports

Before opening a report, check the existing issues to see whether the problem has already been reported. For a useful, reproducible report, include:

- A short, descriptive title and the PySmartIndent version.
- Your Windows version, Notepad++ version, and whether Notepad++ is 32-bit or 64-bit.
- The exact steps to reproduce the problem, including the plugin command you used.
- What you expected to happen and what actually happened. Include the full error message if one appeared.
- A small Python example that demonstrates the issue, especially for incorrect indentation checks or fixes.

Remove passwords, personal information, and other sensitive content from examples before attaching them. If the problem is intermittent, mention how often it occurs and anything else that may help reproduce it.

### Pull Requests

1. Check the existing issues and pull requests, then open an issue first for a substantial change so the approach can be discussed.
2. Create a focused branch from the default branch and make changes only for the feature or fix being proposed. Native plugin code is under `native/src/`; the CMake build configuration is in `native/CMakeLists.txt`; documentation is under `docs/`.
3. Build and test the change in the Windows/Notepad++ environment where this plugin runs. For indentation changes, try a small Python example that covers the reported case and check that unrelated indentation behavior remains unchanged. If you cannot run a relevant check, say so in the pull request.
4. Review the diff before submitting. Do not include generated build output, local IDE settings, or unrelated formatting changes.
5. Open a pull request against the default branch. Explain the problem and solution, link any related issue, and list the checks you ran and their results. Include screenshots or a small reproduction example when they clarify a user-visible change.

Keep pull requests small and focused, and update relevant documentation when behavior or setup instructions change.

### Test Cases

When adding or changing indentation behavior, include a small, readable Python example that exercises the relevant pattern. Cover both the intended correction and nearby cases that should remain unchanged where practical.

## Coding Guidelines
- Keep behavior predictable.
- Preserve existing functionality.
- Test before submitting.

## Development Environment
- Windows
- Notepad++
- w64devkit (GCC)

## Thank You