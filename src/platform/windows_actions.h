#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace launcher {

enum class OpenMode { normal, administrator, inBackground };

// Is told whether it worked, on a thread of its own and as soon as Windows knows: after an administrator's question it can
// take long.
using Told = std::function<void(bool worked)>;

// Opens an item by its id, a file or an address. It does not work when Windows refuses, or the user says no to running it as
// administrator. Does not wait: a window that was hidden just before goes from the screen only when its thread goes on.
void openItem(const std::string& id, OpenMode mode, Told told = {});
// Waits 100 ms at most; what takes longer counts as done. Not for the window's thread.
bool openItemAndWait(const std::string& id, OpenMode mode);

// Starts a program with arguments, without a console window of its own when it is a console program and hidden.
bool runProgram(const std::string& program, const std::string& arguments, bool hidden);

// Opens files and folders in an editor: a program's name or path, or when empty the one Windows has for .lua files. A line
// is for the only file, from 1; 0 for none. Does not wait.
void openInEditor(const std::string& editor, const std::vector<std::string>& paths, int line = 0);

// Opens the folder a file is in, with the file selected. The two are as those above.
void showInFolder(const std::string& path, Told told = {});
bool showInFolderAndWait(const std::string& path);

bool copyText(std::string_view text);

// As Explorer copies them, so they can be pasted into a folder or a message.
bool copyFiles(const std::vector<std::string>& paths);
// Those that are not there now, or cannot be reached. Can wait long for a server or a drive that sleeps.
std::vector<std::string> missingFiles(const std::vector<std::string>& paths);

// What is in an image file, for any program that takes pictures.
bool copyPicture(const std::string& path);
bool copyPictureContent(std::string_view content);

struct Process {
    uint32_t id = 0;
    std::string name;
    std::string path;    // empty for what may not be asked
    uint64_t memory = 0; // in RAM and of nobody else, in bytes, as Task Manager's page Processes shows it
    bool known = false;  // whether it may be asked; what may not cannot be ended either
};

std::vector<Process> runningProcesses();

// How busy a process was, each from 0 to 1 of the whole PC, as Task Manager shows it.
struct ProcessUse {
    double processor = 0;
    double graphics = 0; // of the part of the graphics card that it used most
};
// Of all processes that did something, measured for this long. What cannot be measured is 0.
std::map<uint32_t, ProcessUse> processUse(double seconds, std::stop_token stop);

// Whether a program can be started by this name. One that was installed a moment ago counts too.
bool hasProgram(const std::string& name);

// Into the recycle bin; false when it has no place there, instead of deleting for good.
bool recycle(const std::string& path);

// Moves or renames. False when something is there already.
bool moveFile(const std::string& from, const std::string& to);

// The name guards against another program having got the number since.
bool endProcess(uint32_t id, std::string_view name);

} // namespace launcher
