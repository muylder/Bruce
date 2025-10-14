#include "ducky_editor.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/sd_functions.h"
#include "globals.h"
#include <SD.h>
#include <vector>

class DuckyScriptEditor {
private:
    std::vector<String> lines;
    String currentFilePath;
    bool modified;

    // Navegador de arquivos visual
    String browseFiles(String startPath = "/") {
        File root = SD.open(startPath);
        if (!root || !root.isDirectory()) {
            displayError("Cannot open folder!");
            delay(1500);
            return "";
        }

        std::vector<String> fileList;
        std::vector<bool> isDirectory;

        File file = root.openNextFile();
        while (file) {
            String fileName = String(file.name());

            // Remover o caminho base para mostrar só o nome
            if (fileName.startsWith(startPath)) { fileName = fileName.substring(startPath.length()); }
            if (fileName.startsWith("/")) { fileName = fileName.substring(1); }

            // Pular arquivos de sistema
            if (fileName.startsWith(".")) {
                file = root.openNextFile();
                continue;
            }

            if (file.isDirectory()) {
                fileList.push_back("[DIR] " + fileName);
                isDirectory.push_back(true);
            } else {
                // Mostrar apenas arquivos .txt
                if (fileName.endsWith(".txt")) {
                    fileList.push_back(fileName);
                    isDirectory.push_back(false);
                }
            }

            file = root.openNextFile();
        }
        root.close();

        // Se não houver arquivos
        if (fileList.size() == 0) {
            displayError("No .txt files here!");
            delay(1500);
            return "";
        }

        // Adicionar botão de voltar (exceto na raiz)
        if (startPath != "/") {
            fileList.insert(fileList.begin(), "< Back");
            isDirectory.insert(isDirectory.begin(), true);
        }
        fileList.push_back("< Cancel");
        isDirectory.push_back(false);

        // Criar menu
        options.clear();
        for (int i = 0; i < fileList.size(); i++) {
            String displayName = fileList[i];
            bool isDir = (i < isDirectory.size()) ? isDirectory[i] : false;

            if (displayName == "< Back") {
                options.push_back({displayName.c_str(), [this, startPath]() {
                                       int lastSlash = startPath.lastIndexOf('/', startPath.length() - 2);
                                       String parentPath =
                                           (lastSlash > 0) ? startPath.substring(0, lastSlash) : "/";
                                       browseFiles(parentPath);
                                   }});
            } else if (displayName == "< Cancel") {
                options.push_back({displayName.c_str(), []() {}});
            } else if (isDir) {
                options.push_back({displayName.c_str(), [this, startPath, displayName]() {
                                       String dirName = displayName.substring(6); // Remover "[DIR] "
                                       String newPath = startPath;
                                       if (!newPath.endsWith("/")) newPath += "/";
                                       newPath += dirName;
                                       browseFiles(newPath);
                                   }});
            } else {
                options.push_back({displayName.c_str(), [this, startPath, displayName]() {
                                       String fullPath = startPath;
                                       if (!fullPath.endsWith("/")) fullPath += "/";
                                       fullPath += displayName;
                                       currentFilePath = fullPath;
                                       loadFile(fullPath);
                                   }});
            }
        }

        delay(200);
        loopOptions(options);
        delay(200);

        return currentFilePath;
    }

    void viewScript() {
        tft.fillScreen(bruceConfig.bgColor);
        tft.setTextColor(bruceConfig.priColor);
        tft.setTextSize(1);

        // Header
        tft.fillRect(0, 0, tft.width(), 16, 0x0014);
        tft.setTextColor(0xFFFF, 0x0014);
        String title = "Script: ";
        if (currentFilePath.length() > 0) {
            int lastSlash = currentFilePath.lastIndexOf('/');
            title += currentFilePath.substring(lastSlash + 1);
        }
        if (modified) title += " *";
        tft.drawString(title, 2, 2);

        // Linhas do script
        int y = 20;
        int maxLines = (tft.height() - 36) / 10;

        for (int i = 0; i < lines.size() && i < maxLines; i++) {
            String line = lines[i];

            // Syntax highlighting
            uint16_t color = bruceConfig.priColor;
            if (line.startsWith("REM")) color = 0x7BEF;
            else if (line.startsWith("STRING")) color = 0x07FF;
            else if (line.startsWith("DELAY")) color = 0xFC00;
            else if (line.startsWith("ENTER") || line.startsWith("TAB")) color = 0xF81F;
            else if (line.startsWith("GUI") || line.startsWith("CTRL") || line.startsWith("ALT"))
                color = 0x07E0;

            tft.setTextColor(color, bruceConfig.bgColor);

            String lineNum = String(i + 1) + ": ";
            if (line.length() > 34) line = line.substring(0, 31) + "...";
            tft.drawString(lineNum + line, 2, y);
            y += 10;
        }

        // Footer
        tft.fillRect(0, tft.height() - 16, tft.width(), 16, 0x7BEF);
        tft.setTextColor(0xFFFF, 0x7BEF);
        String info = String(lines.size()) + " lines";
        if (modified) info += " (modified)";
        tft.drawString(info, 2, tft.height() - 14);

        delay(100);
    }

    void saveFile() {
        if (currentFilePath.length() == 0) {
            String filename = keyboard("", 32, "Filename (.txt):");
            if (filename.length() == 0) return;
            if (!filename.endsWith(".txt")) filename += ".txt";

            // Perguntar o diretório
            String dir = keyboard("/", 64, "Save in folder:");
            if (dir.length() == 0) dir = "/";
            if (!dir.endsWith("/")) dir += "/";

            currentFilePath = dir + filename;
        }

        // Criar diretório se não existir
        int lastSlash = currentFilePath.lastIndexOf('/');
        if (lastSlash > 0) {
            String dir = currentFilePath.substring(0, lastSlash);
            if (!SD.exists(dir)) { SD.mkdir(dir); }
        }

        File file = SD.open(currentFilePath, FILE_WRITE);
        if (!file) {
            displayError("Save failed!");
            delay(1500);
            return;
        }

        for (const String &line : lines) { file.println(line); }
        file.close();
        modified = false;

        displaySuccess("Saved!");
        delay(1000);
    }

    bool loadFile(const String &path) {
        if (!SD.exists(path)) {
            displayError("File not found!");
            delay(1500);
            return false;
        }

        File file = SD.open(path, FILE_READ);
        if (!file) {
            displayError("Cannot open!");
            delay(1500);
            return false;
        }

        lines.clear();
        while (file.available()) {
            String line = file.readStringUntil('\n');
            line.trim();
            lines.push_back(line);
        }
        file.close();

        if (lines.size() == 0) lines.push_back("");

        currentFilePath = path;
        modified = false;
        return true;
    }

    void editLineMenu() {
        if (lines.size() == 0) {
            displayError("No lines!");
            delay(1000);
            return;
        }

        std::vector<String> lineOptions;
        for (int i = 0; i < lines.size(); i++) {
            String opt = String(i + 1) + ": " + lines[i];
            if (opt.length() > 30) opt = opt.substring(0, 27) + "...";
            lineOptions.push_back(opt);
        }
        lineOptions.push_back("< Back");

        options.clear();
        for (int i = 0; i < lineOptions.size() - 1; i++) {
            int lineIdx = i;
            options.push_back({lineOptions[i].c_str(), [this, lineIdx]() {
                                   String newContent = keyboard(lines[lineIdx], 128, "Edit:");
                                   lines[lineIdx] = newContent;
                                   modified = true;
                               }});
        }
        options.push_back({"< Back", []() {}});

        delay(200);
        loopOptions(options);
        delay(200);
    }

    void insertMenu() {
        options = {
            {"STRING",
             [this]() {
                 String text = keyboard("", 64, "Text:");
                 lines.push_back("STRING " + text);
                 modified = true;
             }                      },
            {"DELAY",
             [this]() {
                 String ms = keyboard("500", 10, "Milliseconds:");
                 lines.push_back("DELAY " + ms);
                 modified = true;
             }                      },
            {"ENTER",
             [this]() {
                 lines.push_back("ENTER");
                 modified = true;
             }                      },
            {"TAB",
             [this]() {
                 lines.push_back("TAB");
                 modified = true;
             }                      },
            {"ESC",
             [this]() {
                 lines.push_back("ESC");
                 modified = true;
             }                      },
            {"---",          []() {}},
            {"GUI r",
             [this]() {
                 lines.push_back("GUI r");
                 modified = true;
             }                      },
            {"CTRL c",
             [this]() {
                 lines.push_back("CTRL c");
                 modified = true;
             }                      },
            {"CTRL v",
             [this]() {
                 lines.push_back("CTRL v");
                 modified = true;
             }                      },
            {"CTRL ALT DEL",
             [this]() {
                 lines.push_back("CTRL ALT DELETE");
                 modified = true;
             }                      },
            {"ALT F4",
             [this]() {
                 lines.push_back("ALT F4");
                 modified = true;
             }                      },
            {"---",          []() {}},
            {"REM comment",
             [this]() {
                 String comment = keyboard("", 64, "Comment:");
                 lines.push_back("REM " + comment);
                 modified = true;
             }                      },
            {"REPEAT",
             [this]() {
                 String times = keyboard("3", 5, "Times:");
                 lines.push_back("REPEAT " + times);
                 modified = true;
             }                      },
            {"< Back",       []() {}}
        };

        delay(200);
        loopOptions(options);
        delay(200);
    }

    void deleteLineMenu() {
        if (lines.size() == 0) {
            displayError("No lines!");
            delay(1000);
            return;
        }

        std::vector<String> lineOptions;
        for (int i = 0; i < lines.size(); i++) {
            String opt = String(i + 1) + ": " + lines[i];
            if (opt.length() > 30) opt = opt.substring(0, 27) + "...";
            lineOptions.push_back(opt);
        }
        lineOptions.push_back("< Back");

        options.clear();
        for (int i = 0; i < lineOptions.size() - 1; i++) {
            int lineIdx = i;
            options.push_back({lineOptions[i].c_str(), [this, lineIdx]() {
                                   lines.erase(lines.begin() + lineIdx);
                                   modified = true;
                                   displaySuccess("Deleted!");
                                   delay(500);
                               }});
        }
        options.push_back({"< Back", []() {}});

        delay(200);
        loopOptions(options);
        delay(200);
    }

public:
    DuckyScriptEditor() {
        lines.clear();
        currentFilePath = "";
        modified = false;
    }

    void run() {
        // Menu inicial
        options = {
            {"New Script",
             [this]() {
                 String filename = keyboard("", 32, "Filename:");
                 if (filename.length() > 0) {
                     if (!filename.endsWith(".txt")) filename += ".txt";

                     String dir = keyboard("/", 64, "Save in folder:");
                     if (dir.length() == 0) dir = "/";
                     if (!dir.endsWith("/")) dir += "/";

                     currentFilePath = dir + filename;
                     lines.clear();
                     lines.push_back("REM Created with Bruce");
                     lines.push_back("DELAY 1000");
                     modified = true;
                 }
             }                                               },
            {"Browse SD Card", [this]() { browseFiles("/"); }},
            {"< Back",         [this]() { return; }          }
        };

        delay(200);
        loopOptions(options);

        if (currentFilePath.length() == 0) return;

        // Loop do editor
        bool exitEditor = false;
        while (!exitEditor) {
            options = {
                {"View Script",
                 [this]() {
                     viewScript();
                     delay(3000);
                 }                                                       },
                {"Save",           [this]() { saveFile(); }              },
                {"---",            []() {}                               },
                {"Insert Command", [this]() { insertMenu(); }            },
                {"Edit Line",      [this]() { editLineMenu(); }          },
                {"Delete Line",    [this]() { deleteLineMenu(); }        },
                {"Clear All",
                 [this]() {
                     lines.clear();
                     lines.push_back("");
                     modified = true;
                     displaySuccess("Cleared!");
                     delay(500);
                 }                                                       },
                {"---",            []() {}                               },
                {"Exit",           [&exitEditor]() { exitEditor = true; }}
            };

            delay(200);
            loopOptions(options);

            if (exitEditor && modified) {
                options = {
                    {"Save & Exit",       [this]() { saveFile(); }               },
                    {"Exit without save", []() {}                                },
                    {"Cancel",            [&exitEditor]() { exitEditor = false; }}
                };
                delay(200);
                loopOptions(options);
            }
        }
    }
};

void startDuckyEditor() {
    DuckyScriptEditor editor;
    editor.run();
}
