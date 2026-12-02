# PySmartIndent

**Smart Python indentation checking and automatic fixes for Notepad++.**

PySmartIndent is a native Notepad++ plugin that helps detect and repair common indentation problems in Python source files.

Python uses indentation to define code blocks. A misplaced line can therefore break otherwise valid code. PySmartIndent analyzes the indentation structure of the open document and can suggest corrections before applying them.

## Features

- **Check Indentation** – scans the active document for indentation problems.
- **Fix Indentation** – corrects detected indentation blocks.
- **Change Preview** – shows the number of planned tab replacements and indentation-block fixes before changes are applied.
- **Automatic backups** – can create a `.bak` backup before applying corrections.
- **Restore from Backup** – restores a document from its backup.
- **Configurable indentation width** – choose 2, 4, or 8 spaces.
- **Statistics** – view cumulative repair statistics.
- **Local processing** – source files are processed locally; no cloud service is required.

PySmartIndent includes block handling for common Python constructs such as `if`, `elif`, `else`, `for`, `while`, `try`, `except`, `finally`, `with`, `def`, `class`, `match`, and `case`.

It also tracks bracket depth for multi-line expressions so that continued expressions are not treated like ordinary block indentation.

## Installation

PySmartIndent is a Windows plugin for Notepad++.

1. Close Notepad++.
2. Create a folder named `PySmartIndent` inside the Notepad++ `plugins` directory, if it does not already exist.
3. Copy `PySmartIndent.dll` into that folder.

The resulting path should look like this:

```text
Notepad++/
└── plugins/
    └── PySmartIndent/
        └── PySmartIndent.dll
```

4. Start Notepad++.
5. Open **Plugins → PySmartIndent**.

> Use a DLL build that matches your Notepad++ installation. A release package should identify the supported architecture.

## Usage

Open a Python file in Notepad++ and choose a command from **Plugins → PySmartIndent**.

| Command | Description |
|---|---|
| Check Indentation | Checks the active document for indentation problems. |
| Fix Indentation | Previews and applies indentation corrections. |
| Restore from Backup (.bak) | Restores the available backup file. |
| Toggle Automatic Backup | Enables or disables backup creation before corrections. |
| Set Indentation Width | Selects 2, 4, or 8 spaces. |
| Show Statistics | Displays cumulative repair statistics. |

### Keyboard shortcuts

| Action | Shortcut |
|---|---|
| Check Indentation | `Alt + Shift + C` |
| Fix Indentation | `Alt + Shift + I` |

### Safe correction workflow

1. Run **Check Indentation**.
2. Review the reported problems.
3. Run **Fix Indentation**.
4. Review the change preview.
5. Confirm only if you want to apply the proposed changes.
6. Check the document again after correction.

Keep a separate copy of important source files before using automatic correction. Enable automatic backups in the plugin if you want PySmartIndent to create a `.bak` file before making changes.

## Limitations

PySmartIndent uses its own indentation and block analysis. It is not a complete Python parser and cannot guarantee correct interpretation of every possible Python syntax pattern.

Always review automatically corrected code, especially in complex files or code containing unusual string, comment, or continuation constructs. Please report reproducible problems with a small example file whenever possible.

## Building from source

The native plugin source code and CMake build configuration are located in `native/`.

The repository includes a build script at `native/src/build.bat`. Build requirements and commands may depend on the local Windows compiler environment.

Contributions that improve the build documentation are welcome. Please do not commit generated build directories or local IDE settings.

## Contributing

Contributions are welcome!

You can help by:

- Reporting bugs and unexpected corrections.
- Providing small Python files that reproduce an issue.
- Adding test cases for difficult indentation patterns.
- Improving documentation.
- Submitting focused code changes.

Please read [CONTRIBUTING.md](docs/CONTRIBUTING.md) before submitting a contribution. Keep changes focused and preserve existing behavior wherever possible.

## Project status

PySmartIndent is being prepared for its first public release. The current plugin identifies itself as **v1.0.0**.

The project is developed with an emphasis on predictable behavior, careful correction, and practical testing. As with any automatic source-code modification tool, users should review changes and keep backups.

## License

PySmartIndent is intended to be released under the **GNU General Public License v3.0 (GPL-3.0)**.

The repository should include the complete `LICENSE` file before public release.

---

*Made for Python developers using Notepad++.*
