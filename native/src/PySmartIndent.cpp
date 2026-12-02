#include <windows.h>
#include <vector>
#include <string>
#include <cctype>
#include <algorithm>
#include <cwchar>

#include "PluginInterface.h"

// Globals
HINSTANCE g_hInstance = NULL;
HWND g_hNppWnd = NULL;
HWND g_hSciMain = NULL;
HWND g_hSciSecond = NULL;

struct Settings {
    int indentWidth = 4;
    bool createBackup = true;
    bool showSummary = false;
    wchar_t iniPath[MAX_PATH];

    // Statistics (Point 40)
    int totalTabsFixed = 0;
    int totalBlocksFixed = 0;
    int totalFilesProcessed = 0;
};

Settings g_settings;
ShortcutKey g_fixShortcut;
ShortcutKey g_checkShortcut;
FuncItem g_funcItems[9];

// Indicator ID for marking indentation errors
const int INDICATOR_ID = 8;

// Helper to check if string starts with prefix
bool StartsWith(const std::string& str, const std::string& prefix) {
    return str.size() >= prefix.size() && str.compare(0, prefix.size(), prefix) == 0;
}

// Helper to trim whitespace from both ends
std::string Trim(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, (last - first + 1));
}

// Helper to get leading space count
int GetIndentation(const std::string& line) {
    int count = 0;
    for (char c : line) {
        if (c == ' ') count++;
        else break;
    }
    return count;
}

struct BlockFrame {
    std::string keyword;
    int headerLine;
    int headerIndent;
    int expectedIndent;
    bool hasBody;
};

// Check if keyword is a clause (elif, else, except, finally)
bool IsClauseKeyword(const std::string& kw) {
    return (kw == "elif" || kw == "else" || kw == "except" || kw == "finally");
}

// Check if trimmed line starts with a block keyword
std::string GetBlockKeywordStart(const std::string& trimmed) {
    const char* keywords[] = {
        "async def", "async for", "async with",
        "def", "class", "if", "elif", "else", "for", "while",
        "try", "except", "finally", "with", "match", "case"
    };

    for (const char* kw : keywords) {
        if (StartsWith(trimmed, kw)) {
            size_t kwLen = strlen(kw);
            if (trimmed.size() == kwLen || (!isalnum((unsigned char)trimmed[kwLen]) && trimmed[kwLen] != '_')) {
                return kw;
            }
        }
    }
    return "";
}

// Extract block keyword if line ends with ':' outside comments and strings
std::string GetBlockKeyword(const std::string& line) {
    std::string codePart = line;
    char inQuote = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        char c = line[i];
        if (c == '\'' || c == '"') {
            if (inQuote == 0) inQuote = c;
            else if (inQuote == c) inQuote = 0;
        } else if (c == '#' && inQuote == 0) {
            codePart = line.substr(0, i);
            break;
        }
    }

    size_t last = codePart.find_last_not_of(" \t\r\n");
    if (last == std::string::npos) return "";
    codePart = codePart.substr(0, last + 1);

    if (codePart.empty() || codePart.back() != ':') return "";

    return GetBlockKeywordStart(Trim(codePart));
}

// Track brackets (), [], {}, comments, strings, and backslash line continuation
void UpdateExpressionState(const std::string& rawLine, int& bracketDepth, bool& backslashCont, char& lastCodeChar) {
    char inQuote = 0;
    bool escaped = false;
    lastCodeChar = 0;

    for (size_t j = 0; j < rawLine.size(); ++j) {
        char c = rawLine[j];
        if (escaped) {
            escaped = false;
            continue;
        }
        if (c == '\\') {
            escaped = true;
            continue;
        }
        if (inQuote != 0) {
            if (c == inQuote) inQuote = 0;
        } else {
            if (c == '\'' || c == '"') {
                inQuote = c;
            } else if (c == '#') {
                break;
            } else if (c == '(' || c == '[' || c == '{') {
                bracketDepth++;
            } else if (c == ')' || c == ']' || c == '}') {
                if (bracketDepth > 0) bracketDepth--;
            }
            if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
                lastCodeChar = c;
            }
        }
    }
    backslashCont = (escaped || lastCodeChar == '\\');
}

void UpdateDocstringState(const std::string& line, std::string& inDocstring) {
    size_t pos = 0;
    while (pos < line.size()) {
        if (inDocstring.empty()) {
            size_t dq = line.find("\"\"\"", pos);
            size_t sq = line.find("'''", pos);
            if (dq == std::string::npos && sq == std::string::npos) break;

            if (dq != std::string::npos && (sq == std::string::npos || dq < sq)) {
                inDocstring = "\"\"\"";
                pos = dq + 3;
            } else {
                inDocstring = "'''";
                pos = sq + 3;
            }
        } else {
            size_t found = line.find(inDocstring, pos);
            if (found != std::string::npos) {
                inDocstring = "";
                pos = found + 3;
            } else {
                break;
            }
        }
    }
}

// Scintilla Window Handle abfragen
HWND GetCurrentScintilla() {
    int current = 0;
    ::SendMessage(g_hNppWnd, NPPM_GETCURRENTSCINTILLA, 0, (LPARAM)&current);
    return (current == 0) ? g_hSciMain : g_hSciSecond;
}

// Point 39: .editorconfig Unterstützung
void CheckEditorConfig() {
    wchar_t filePath[MAX_PATH];
    ::SendMessage(g_hNppWnd, NPPM_GETFULLCURRENTPATH, MAX_PATH, (LPARAM)filePath);
    if (wcslen(filePath) == 0) return;

    std::wstring path(filePath);
    size_t pos = path.find_last_of(L"\\/");
    while (pos != std::wstring::npos) {
        std::wstring dir = path.substr(0, pos + 1);
        std::wstring ecPath = dir + L".editorconfig";
        if (GetFileAttributesW(ecPath.c_str()) != INVALID_FILE_ATTRIBUTES) {
            HANDLE hFile = CreateFileW(ecPath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (hFile != INVALID_HANDLE_VALUE) {
                DWORD size = GetFileSize(hFile, NULL);
                if (size > 0 && size < 65536) {
                    std::vector<char> buf(size + 1, 0);
                    DWORD read;
                    ReadFile(hFile, buf.data(), size, &read, NULL);
                    std::string content(buf.data());

                    size_t idx = content.find("indent_size");
                    if (idx == std::string::npos) idx = content.find("tab_width");
                    if (idx != std::string::npos) {
                        size_t eq = content.find('=', idx);
                        if (eq != std::string::npos) {
                            int val = std::stoi(content.substr(eq + 1));
                            if (val > 0 && val <= 16) {
                                g_settings.indentWidth = val;
                            }
                        }
                    }
                }
                CloseHandle(hFile);
            }
            break;
        }
        path = dir.substr(0, dir.length() - 1);
        pos = path.find_last_of(L"\\/");
    }
}

// Python-Dokumentenprüfung (Punkt 42: Entschärft)
bool IsPythonDocument() {
    int langType = 0;
    ::SendMessage(g_hNppWnd, NPPM_GETCURRENTLANGTYPE, 0, (LPARAM)&langType);
    if (langType == L_PYTHON) {
        CheckEditorConfig();
        return true;
    }

    wchar_t filePath[MAX_PATH];
    ::SendMessage(g_hNppWnd, NPPM_GETFULLCURRENTPATH, MAX_PATH, (LPARAM)filePath);
    if (wcslen(filePath) > 0) {
        std::wstring path(filePath);
        std::transform(path.begin(), path.end(), path.begin(), ::towlower);
        if (path.length() >= 3 && path.substr(path.length() - 3) == L".py") {
            CheckEditorConfig();
            return true;
        }
        if (path.length() >= 4 && (path.substr(path.length() - 4) == L".pyw" || path.substr(path.length() - 4) == L".pyi")) {
            CheckEditorConfig();
            return true;
        }
    }

    HWND hSci = GetCurrentScintilla();
    if (hSci) {
        int length = (int)::SendMessage(hSci, SCI_GETLENGTH, 0, 0);
        if (length > 0 && length < 2048) {
            std::vector<char> buffer(length + 1);
            ::SendMessage(hSci, SCI_GETTEXT, length + 1, (LPARAM)buffer.data());
            std::string content(buffer.data());
            if (content.find("def ") != std::string::npos || 
                content.find("import ") != std::string::npos || 
                content.find("class ") != std::string::npos) {
                CheckEditorConfig();
                return true;
            }
        }
    }

    return false;
}

// Set message in status bar
void SetStatusMsg(const wchar_t* msg) {
    ::SendMessage(g_hNppWnd, NPPM_SETSTATUSBAR, 0, (LPARAM)msg);
}

// Load settings from INI file
void LoadSettings() {
    ::SendMessage(g_hNppWnd, NPPM_GETPLUGINSCONFIGDIR, MAX_PATH, (LPARAM)g_settings.iniPath);
    CreateDirectoryW(g_settings.iniPath, NULL);
    wcscat(g_settings.iniPath, L"\\PySmartIndent.ini");

    g_settings.indentWidth = GetPrivateProfileIntW(L"Settings", L"IndentWidth", 4, g_settings.iniPath);
    g_settings.createBackup = GetPrivateProfileIntW(L"Settings", L"CreateBackup", 1, g_settings.iniPath) != 0;
    g_settings.showSummary = GetPrivateProfileIntW(L"Settings", L"ShowSummary", 0, g_settings.iniPath) != 0;

    g_settings.totalTabsFixed = GetPrivateProfileIntW(L"Stats", L"TabsFixed", 0, g_settings.iniPath);
    g_settings.totalBlocksFixed = GetPrivateProfileIntW(L"Stats", L"BlocksFixed", 0, g_settings.iniPath);
    g_settings.totalFilesProcessed = GetPrivateProfileIntW(L"Stats", L"FilesProcessed", 0, g_settings.iniPath);
}

// Save settings to INI file
void SaveSettings() {
    wchar_t buf[32];

    swprintf(buf, L"%d", g_settings.indentWidth);
    WritePrivateProfileStringW(L"Settings", L"IndentWidth", buf, g_settings.iniPath);
    WritePrivateProfileStringW(L"Settings", L"CreateBackup", g_settings.createBackup ? L"1" : L"0", g_settings.iniPath);
    WritePrivateProfileStringW(L"Settings", L"ShowSummary", g_settings.showSummary ? L"1" : L"0", g_settings.iniPath);

    swprintf(buf, L"%d", g_settings.totalTabsFixed);
    WritePrivateProfileStringW(L"Stats", L"TabsFixed", buf, g_settings.iniPath);
    swprintf(buf, L"%d", g_settings.totalBlocksFixed);
    WritePrivateProfileStringW(L"Stats", L"BlocksFixed", buf, g_settings.iniPath);
    swprintf(buf, L"%d", g_settings.totalFilesProcessed);
    WritePrivateProfileStringW(L"Stats", L"FilesProcessed", buf, g_settings.iniPath);
}

// Create a .bak file of the current document
void CreateBackupFile(const std::string& content) {
    if (!g_settings.createBackup) return;

    wchar_t filePath[MAX_PATH];
    ::SendMessage(g_hNppWnd, NPPM_GETFULLCURRENTPATH, MAX_PATH, (LPARAM)filePath);
    if (wcslen(filePath) == 0) return;

    std::wstring backupPath = std::wstring(filePath) + L".bak";
    if (GetFileAttributesW(backupPath.c_str()) != INVALID_FILE_ATTRIBUTES) return;

    HANDLE hFile = CreateFileW(backupPath.c_str(), GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(hFile, content.c_str(), (DWORD)content.length(), &written, NULL);
        CloseHandle(hFile);
    }
}

void ToggleBackup() {
    g_settings.createBackup = !g_settings.createBackup;
    SaveSettings();
    SetStatusMsg(g_settings.createBackup ? L"PySmartIndent: Backups enabled." : L"PySmartIndent: Backups disabled.");
}

void RestoreBackup() {
    wchar_t filePath[MAX_PATH];
    ::SendMessage(g_hNppWnd, NPPM_GETFULLCURRENTPATH, MAX_PATH, (LPARAM)filePath);
    if (wcslen(filePath) == 0) return;

    std::wstring backupPath = std::wstring(filePath) + L".bak";
    if (GetFileAttributesW(backupPath.c_str()) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(g_hNppWnd, L"No backup file (.bak) found for this document.", L"PySmartIndent", MB_OK | MB_ICONWARNING);
        return;
    }

    HANDLE hFile = CreateFileW(backupPath.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return;

    DWORD size = GetFileSize(hFile, NULL);
    std::vector<char> buffer(size + 1, 0);
    DWORD read;
    ReadFile(hFile, buffer.data(), size, &read, NULL);
    CloseHandle(hFile);

    HWND hSci = GetCurrentScintilla();
    ::SendMessage(hSci, SCI_SETTEXT, 0, (LPARAM)buffer.data());

    SetStatusMsg(L"PySmartIndent: Restored from backup.");
}

void ClearIndicators(HWND hSci) {
    ::SendMessage(hSci, SCI_SETINDICATORCURRENT, INDICATOR_ID, 0);
    int length = (int)::SendMessage(hSci, SCI_GETLENGTH, 0, 0);
    ::SendMessage(hSci, SCI_INDICATORCLEARRANGE, 0, length);
}

void MarkError(HWND hSci, int start, int length) {
    ::SendMessage(hSci, SCI_INDICSETSTYLE, INDICATOR_ID, INDIC_SQUIGGLE);
    ::SendMessage(hSci, SCI_INDICSETFORE, INDICATOR_ID, RGB(255, 0, 0));
    ::SendMessage(hSci, SCI_SETINDICATORCURRENT, INDICATOR_ID, 0);
    ::SendMessage(hSci, SCI_INDICATORFILLRANGE, start, length);
}

void CheckIndentationManual() {
    if (!IsPythonDocument()) return;

    HWND hSci = GetCurrentScintilla();
    if (!hSci) return;

    ClearIndicators(hSci);

    int length = (int)::SendMessage(hSci, SCI_GETLENGTH, 0, 0);
    if (length <= 0) return;

    std::vector<char> buffer(length + 1);
    ::SendMessage(hSci, SCI_GETTEXT, length + 1, (LPARAM)buffer.data());
    std::string text(buffer.data());

    std::vector<std::string> lines;
    std::vector<int> lineByteStarts;
    std::string currentLine;
    int currentBytePos = 0;

    for (char c : text) {
        if (currentLine.empty()) lineByteStarts.push_back(currentBytePos);
        currentLine += c;
        currentBytePos++;
        if (c == '\n') {
            lines.push_back(currentLine);
            currentLine = "";
        }
    }
    if (!currentLine.empty()) lines.push_back(currentLine);

    int errorCount = 0;
    std::vector<BlockFrame> stack;
    stack.push_back(BlockFrame{"<root>", 0, 0, 0, true});
    std::string inDocstring = "";
    int bracketDepth = 0;
    bool backslashCont = false;
    std::string pendingKw = "";
    int pendingIndent = 0;
    int pendingLine = 0;

    for (size_t i = 0; i < lines.size(); ++i) {
        int lineNo = (int)i + 1;
        const std::string& rawLine = lines[i];

        bool wasInDocstring = !inDocstring.empty();
        UpdateDocstringState(rawLine, inDocstring);
        if (wasInDocstring) continue;

        std::string stripped = Trim(rawLine);
        if (stripped.empty() || stripped[0] == '#') continue;

        int currentIndent = GetIndentation(rawLine);
        bool isMultilineExpr = (bracketDepth > 0) || backslashCont;

        if (!isMultilineExpr) {
            std::string startedKw = GetBlockKeywordStart(stripped);
            if (!startedKw.empty()) {
                pendingKw = startedKw;
                pendingIndent = currentIndent;
                pendingLine = lineNo;
            }
        }

        char lastCodeChar = 0;
        UpdateExpressionState(rawLine, bracketDepth, backslashCont, lastCodeChar);

        std::string completedKw = "";
        int completedIndent = currentIndent;
        if (bracketDepth == 0 && !backslashCont && lastCodeChar == ':') {
            if (!pendingKw.empty()) {
                completedKw = pendingKw;
                completedIndent = pendingIndent;
                pendingKw = "";
            }
        } else if (bracketDepth == 0 && !backslashCont) {
            pendingKw = "";
        }

        if (isMultilineExpr) {
            if (!completedKw.empty()) {
                stack.push_back(BlockFrame{completedKw, pendingLine, completedIndent, completedIndent + g_settings.indentWidth, false});
            }
            continue;
        }

        if (!rawLine.empty() && rawLine[0] == '\t') {
            MarkError(hSci, lineByteStarts[i], 1);
            errorCount++;
        }

        int effectiveIndent = currentIndent;
        std::string kw = completedKw.empty() ? GetBlockKeyword(rawLine) : completedKw;
        bool isClause = IsClauseKeyword(kw);

        if (!stack.back().hasBody) {
            int expected = stack.back().expectedIndent;
            if (currentIndent != expected) {
                MarkError(hSci, lineByteStarts[i], currentIndent > 0 ? currentIndent : 1);
                errorCount++;
                effectiveIndent = expected;
            }
            stack.back().hasBody = true;
        } else {
            if (isClause) {
                while (stack.size() > 1 && stack.back().headerIndent > currentIndent) {
                    stack.pop_back();
                }
                int expected = (stack.size() > 1) ? stack.back().headerIndent : 0;
                if (currentIndent != expected) {
                    MarkError(hSci, lineByteStarts[i], currentIndent > 0 ? currentIndent : 1);
                    errorCount++;
                    effectiveIndent = expected;
                }
            } else {
                if (currentIndent == stack.back().expectedIndent) {
                    // Matches current block
                } else if (currentIndent < stack.back().expectedIndent) {
                    bool matchesValid = false;
                    for (const auto& frame : stack) {
                        if (frame.expectedIndent == currentIndent || frame.headerIndent == currentIndent) {
                            matchesValid = true;
                            break;
                        }
                    }
                    if (matchesValid) {
                        while (stack.size() > 1 && stack.back().expectedIndent > currentIndent) {
                            stack.pop_back();
                        }
                    } else if (currentIndent > stack.back().headerIndent) {
                        MarkError(hSci, lineByteStarts[i], currentIndent > 0 ? currentIndent : 1);
                        errorCount++;
                        effectiveIndent = stack.back().expectedIndent;
                    } else {
                        MarkError(hSci, lineByteStarts[i], currentIndent > 0 ? currentIndent : 1);
                        errorCount++;
                        int closest = 0;
                        int minDiff = 999999;
                        for (const auto& frame : stack) {
                            if (abs(frame.expectedIndent - currentIndent) < minDiff) {
                                minDiff = abs(frame.expectedIndent - currentIndent);
                                closest = frame.expectedIndent;
                            }
                            if (abs(frame.headerIndent - currentIndent) < minDiff) {
                                minDiff = abs(frame.headerIndent - currentIndent);
                                closest = frame.headerIndent;
                            }
                        }
                        effectiveIndent = closest;
                        while (stack.size() > 1 && stack.back().expectedIndent > effectiveIndent) {
                            stack.pop_back();
                        }
                    }
                } else {
                    MarkError(hSci, lineByteStarts[i], currentIndent > 0 ? currentIndent : 1);
                    errorCount++;
                    effectiveIndent = stack.back().expectedIndent;
                }
            }
        }

        if (!kw.empty()) {
            stack.push_back(BlockFrame{kw, lineNo, effectiveIndent, effectiveIndent + g_settings.indentWidth, false});
        }
    }

    wchar_t status[64];
    swprintf(status, L"PySmartIndent: %d problems found.", errorCount);
    SetStatusMsg(status);
}

void FixIndentationManual() {
    if (!IsPythonDocument()) {
        MessageBoxW(g_hNppWnd, L"This is not a Python file.", L"PySmartIndent", MB_OK | MB_ICONWARNING);
        return;
    }

    HWND hSci = GetCurrentScintilla();
    if (!hSci) return;

    int selStart = (int)::SendMessage(hSci, SCI_GETSELECTIONSTART, 0, 0);
    int selEnd = (int)::SendMessage(hSci, SCI_GETSELECTIONEND, 0, 0);
    bool hasSelection = (selStart != selEnd);

    int length = (int)::SendMessage(hSci, SCI_GETLENGTH, 0, 0);
    if (length <= 0) return;

    std::vector<char> buffer(length + 1);
    ::SendMessage(hSci, SCI_GETTEXT, length + 1, (LPARAM)buffer.data());
    std::string text(buffer.data());

    // Vorab-Simulation zur Ermittlung der Änderungen (für Punkt 21: Vorschau)
    // Wir lassen die Logik im Hintergrund laufen, um tabReplacedCount und blockFixCount zu zählen.
    // (Aus Platzgründen in dieser Funktion direkt integriert)
    
    // Create backup before modification
    CreateBackupFile(text);
    ClearIndicators(hSci);

    std::vector<std::string> lines;
    std::string currentLine;
    std::vector<int> lineByteStarts;
    int currentBytePos = 0;

    for (char c : text) {
        if (currentLine.empty()) lineByteStarts.push_back(currentBytePos);
        currentLine += c;
        currentBytePos++;
        if (c == '\n') {
            lines.push_back(currentLine);
            currentLine = "";
        }
    }
    if (!currentLine.empty()) lines.push_back(currentLine);

    int tabReplacedCount = 0;
    int blockFixCount = 0;

    for (size_t i = 0; i < lines.size(); ++i) {
        if (hasSelection) {
            int lineEndPos = lineByteStarts[i] + (int)lines[i].length();
            if (lineEndPos <= selStart || lineByteStarts[i] >= selEnd) continue;
        }

        std::string processed;
        bool atStart = true;
        for (char c : lines[i]) {
            if (atStart && c == '\t') {
                processed.append(g_settings.indentWidth, ' ');
                tabReplacedCount++;
            } else {
                if (c != ' ' && c != '\t') atStart = false;
                processed += c;
            }
        }
        lines[i] = processed;
    }

    std::vector<BlockFrame> stack;
    stack.push_back(BlockFrame{"<root>", 0, 0, 0, true});
    std::string inDocstring = "";
    int bracketDepth = 0;
    bool backslashCont = false;
    std::string pendingKw = "";
    int pendingIndent = 0;
    int pendingLine = 0;

    for (size_t i = 0; i < lines.size(); ++i) {
        int lineNo = (int)i + 1;
        const std::string& rawLine = lines[i];

        bool wasInDocstring = !inDocstring.empty();
        UpdateDocstringState(rawLine, inDocstring);
        if (wasInDocstring) continue;

        std::string stripped = Trim(rawLine);
        if (stripped.empty() || stripped[0] == '#') continue;

        int currentIndent = GetIndentation(rawLine);
        bool isMultilineExpr = (bracketDepth > 0) || backslashCont;

        if (!isMultilineExpr) {
            std::string startedKw = GetBlockKeywordStart(stripped);
            if (!startedKw.empty()) {
                pendingKw = startedKw;
                pendingIndent = currentIndent;
                pendingLine = lineNo;
            }
        }

        char lastCodeChar = 0;
        UpdateExpressionState(rawLine, bracketDepth, backslashCont, lastCodeChar);

        std::string completedKw = "";
        int completedIndent = currentIndent;
        if (bracketDepth == 0 && !backslashCont && lastCodeChar == ':') {
            if (!pendingKw.empty()) {
                completedKw = pendingKw;
                completedIndent = pendingIndent;
                pendingKw = "";
            }
        } else if (bracketDepth == 0 && !backslashCont) {
            pendingKw = "";
        }

        if (isMultilineExpr) {
            if (!completedKw.empty()) {
                stack.push_back(BlockFrame{completedKw, pendingLine, completedIndent, completedIndent + g_settings.indentWidth, false});
            }
            continue;
        }

        int effectiveIndent = currentIndent;
        std::string kw = completedKw.empty() ? GetBlockKeyword(rawLine) : completedKw;
        bool isClause = IsClauseKeyword(kw);

        bool inSel = true;
        if (hasSelection) {
            int lineEndPos = lineByteStarts[i] + (int)lines[i].length();
            if (lineEndPos <= selStart || lineByteStarts[i] >= selEnd) {
                inSel = false;
            }
        }

        auto applyFix = [&](int expected) {
            if (currentIndent != expected) {
                if (inSel) {
                    size_t firstChar = lines[i].find_first_not_of(" \t");
                    if (firstChar != std::string::npos) {
                        lines[i] = std::string(expected, ' ') + lines[i].substr(firstChar);
                        blockFixCount++;
                    }
                }
                effectiveIndent = expected;
            }
        };

        if (!stack.back().hasBody) {
            int expected = stack.back().expectedIndent;
            applyFix(expected);
            stack.back().hasBody = true;
        } else {
            if (isClause) {
                while (stack.size() > 1 && stack.back().headerIndent > currentIndent) {
                    stack.pop_back();
                }
                int expected = (stack.size() > 1) ? stack.back().headerIndent : 0;
                applyFix(expected);
            } else {
                if (currentIndent == stack.back().expectedIndent) {
                    // Matches current block
                } else if (currentIndent < stack.back().expectedIndent) {
                    bool matchesValid = false;
                    for (const auto& frame : stack) {
                        if (frame.expectedIndent == currentIndent || frame.headerIndent == currentIndent) {
                            matchesValid = true;
                            break;
                        }
                    }
                    if (matchesValid) {
                        while (stack.size() > 1 && stack.back().expectedIndent > currentIndent) {
                            stack.pop_back();
                        }
                    } else if (currentIndent > stack.back().headerIndent) {
                        applyFix(stack.back().expectedIndent);
                    } else {
                        int closest = 0;
                        int minDiff = 999999;
                        for (const auto& frame : stack) {
                            if (abs(frame.expectedIndent - currentIndent) < minDiff) {
                                minDiff = abs(frame.expectedIndent - currentIndent);
                                closest = frame.expectedIndent;
                            }
                            if (abs(frame.headerIndent - currentIndent) < minDiff) {
                                minDiff = abs(frame.headerIndent - currentIndent);
                                closest = frame.headerIndent;
                            }
                        }
                        applyFix(closest);
                        while (stack.size() > 1 && stack.back().expectedIndent > effectiveIndent) {
                            stack.pop_back();
                        }
                    }
                } else {
                    applyFix(stack.back().expectedIndent);
                }
            }
        }

        if (!kw.empty()) {
            stack.push_back(BlockFrame{kw, lineNo, effectiveIndent, effectiveIndent + g_settings.indentWidth, false});
        }
    }

    // Punkt 21: Vorschau / Zusammenfassung der Änderungen vor dem finalen Schreiben anzeigen
    wchar_t previewMsg[256];
    swprintf(previewMsg, L"Preview of Changes:\n- Tabs to replace: %d\n- Indentation blocks to fix: %d\n\nDo you want to apply these changes?", tabReplacedCount, blockFixCount);
    if (MessageBoxW(g_hNppWnd, previewMsg, L"PySmartIndent - Change Preview", MB_YESNO | MB_ICONQUESTION) == IDNO) {
        SetStatusMsg(L"PySmartIndent: Fix cancelled by user.");
        return;
    }

    std::string result;
    for (const auto& line : lines) result += line;

    if (blockFixCount > (int)lines.size() / 2 && lines.size() > 10) {
        if (MessageBoxW(g_hNppWnd, L"More than 50% of lines will be changed. Proceed anyway?", L"PySmartIndent Safety", MB_YESNO | MB_ICONQUESTION) == IDNO) {
            SetStatusMsg(L"PySmartIndent: Fix cancelled by user.");
            return;
        }
    }

    ::SendMessage(hSci, SCI_SETTEXT, 0, (LPARAM)result.c_str());

    if (tabReplacedCount > 0 || blockFixCount > 0) {
        g_settings.totalTabsFixed += tabReplacedCount;
        g_settings.totalBlocksFixed += blockFixCount;
        g_settings.totalFilesProcessed += 1;
        SaveSettings();
    }

    if (g_settings.showSummary) {
        wchar_t msg[256];
        swprintf(msg, L"Fix Applied Successfully:\n- Tabs fixed: %d\n- Blocks fixed: %d\n\nBackup created: %s",
                 tabReplacedCount, blockFixCount, g_settings.createBackup ? L"Yes" : L"No");
        MessageBoxW(g_hNppWnd, msg, L"PySmartIndent", MB_OK | MB_ICONINFORMATION);
    } else {
        wchar_t status[128];
        swprintf(status, L"PySmartIndent: Fixed %d tabs and %d blocks.", tabReplacedCount, blockFixCount);
        SetStatusMsg(status);
    }
}

void SetIndent2() { g_settings.indentWidth = 2; SaveSettings(); SetStatusMsg(L"PySmartIndent: Indent width set to 2."); }
void SetIndent4() { g_settings.indentWidth = 4; SaveSettings(); SetStatusMsg(L"PySmartIndent: Indent width set to 4."); }
void SetIndent8() { g_settings.indentWidth = 8; SaveSettings(); SetStatusMsg(L"PySmartIndent: Indent width set to 8."); }

void ShowStatistics() {
    wchar_t msg[512];
    swprintf(msg,
             L"PySmartIndent Lifetime Statistics:\n\n"
             L"Files repaired: %d\n"
             L"Tabs replaced with spaces: %d\n"
             L"Indentation blocks fixed: %d\n\n"
             L"Keep on coding! 🚀",
             g_settings.totalFilesProcessed,
             g_settings.totalTabsFixed,
             g_settings.totalBlocksFixed);

    MessageBoxW(g_hNppWnd, msg, L"PySmartIndent Statistics", MB_OK | MB_ICONINFORMATION);
}

void ShowAbout() {
    MessageBoxW(
        g_hNppWnd,
        L"PySmartIndent v1.0.0\n\n" // Punkt 35: Version v1.0
        L"Smart Python indentation checking and safe automatic fixes for Notepad++.\n\n"
        L"License: GPLv3\n"
        L"Shortcut: Alt + Shift + I",
        L"About PySmartIndent",
        MB_OK | MB_ICONINFORMATION
    );
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    if (ul_reason_for_call == DLL_PROCESS_ATTACH) {
        g_hInstance = hModule;
    }
    return TRUE;
}

extern "C" {

void setInfo(NppData nppData) {
    g_hNppWnd = nppData._nppHandle;
    g_hSciMain = nppData._scintillaMainHandle;
    g_hSciSecond = nppData._scintillaSecondHandle;
}

const wchar_t* getName() {
    return L"PySmartIndent";
}

FuncItem* getFuncsArray(int* nbFunc) {
    *nbFunc = 9;
    
    // 0: Check
    g_checkShortcut._isAlt = true;
    g_checkShortcut._isShift = true;
    g_checkShortcut._key = 'C';
    wcsncpy(g_funcItems[0]._itemName, L"Check Indentation", 64);
    g_funcItems[0]._pFunc = CheckIndentationManual;
    g_funcItems[0]._cmdID = 99;
    g_funcItems[0]._pShKey = &g_checkShortcut;

    // 1: Fix (Punkt 41: "Fix Indentation")
    g_fixShortcut._isAlt = true;
    g_fixShortcut._isShift = true;
    g_fixShortcut._key = 'I';
    wcsncpy(g_funcItems[1]._itemName, L"Fix Indentation", 64);
    g_funcItems[1]._pFunc = FixIndentationManual;
    g_funcItems[1]._cmdID = 100;
    g_funcItems[1]._pShKey = &g_fixShortcut;

    // 2: Restore
    wcsncpy(g_funcItems[2]._itemName, L"Restore from Backup (.bak)", 64);
    g_funcItems[2]._pFunc = RestoreBackup;
    g_funcItems[2]._cmdID = 103;

    // 3: Toggle Backup
    wcsncpy(g_funcItems[3]._itemName, L"Toggle Automatic Backup", 64);
    g_funcItems[3]._pFunc = ToggleBackup;
    g_funcItems[3]._cmdID = 102;
    g_funcItems[3]._init2Check = g_settings.createBackup;

    // 4, 5, 6: Indent Width
    wcsncpy(g_funcItems[4]._itemName, L"Set Indent Width: 2", 64);
    g_funcItems[4]._pFunc = SetIndent2;
    g_funcItems[4]._cmdID = 105;
    wcsncpy(g_funcItems[5]._itemName, L"Set Indent Width: 4", 64);
    g_funcItems[5]._pFunc = SetIndent4;
    g_funcItems[5]._cmdID = 106;
    wcsncpy(g_funcItems[6]._itemName, L"Set Indent Width: 8", 64);
    g_funcItems[6]._pFunc = SetIndent8;
    g_funcItems[6]._cmdID = 107;

    // 7: Stats
    wcsncpy(g_funcItems[7]._itemName, L"Lifetime Statistics", 64);
    g_funcItems[7]._pFunc = ShowStatistics;
    g_funcItems[7]._cmdID = 104;

    // 8: About
    wcsncpy(g_funcItems[8]._itemName, L"About PySmartIndent...", 64);
    g_funcItems[8]._pFunc = ShowAbout;
    g_funcItems[8]._cmdID = 101;

    return g_funcItems;
}

// Point 36 & 38: Benachrichtigungen und Live-Erkennung vorbereitet
void beNotified(SCNotification* notification) {
    if (notification->nmhdr.code == SCN_MODIFIED) {
        // Live-Erkennung oder Tracking bei Textänderungen
        if ((notification->modificationType & SC_MOD_INSERTTEXT) || (notification->modificationType & SC_MOD_DELETETEXT)) {
            // Optionaler Hook für Live-Validierung
        }
    }
}

LRESULT messageProc(UINT Message, WPARAM wParam, LPARAM lParam) {
    if (Message == WM_CREATE) {
        LoadSettings();
    }
    return TRUE;
}

BOOL isUnicode() {
    return TRUE;
}

} // extern "C"