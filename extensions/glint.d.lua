---@meta
-- What extensions can call, for editors with the Lua language server. The launcher does not load this file.
-- Functions marked "waits" let the other extensions go on, and work only in a query or an action, not while init.lua
-- runs.

---@class glint.Action One of `action`, `page` and `query`.
---@field title? string In `actions` only.
---@field action? fun()
---@field page? fun(query: string): glint.Rows? Opens a page of its own, which this function answers.
---@field query? string Puts this into the field.
---@field confirm? boolean|string Asks once more before the action; a text says what it does.
---@field keepOpen? boolean The panel stays, and asks again when the action has ended.
---@field again? boolean For what is often done several times, such as pasting. Shift with its key (Shift+Enter for the first) does it
---too, and the panel stays: the rows as they are, and what was typed selected, so that typing goes on to the next one.
---@field symbol? string An SF Symbol of the launcher's symbols.txt.
---@field shortcut? string "ctrl+d", "ctrl+shift+enter", "f2"

---@class glint.Preview
---@field file? string A file, shown as what it is.
---@field text? string
---@field code? boolean|"lua" The text in a font with equal widths; "lua" also gives it colors.
---@field open? boolean It opens by itself, unless the owner has set that previews open only with their key, or `preview = false` for
---the extension. false: only with its key.
---@field facts? string[][] `{ { "Name", "Value" }, ... }`, 20 at most: lines below the title, in place of the kind, size and time of its file.

---@class glint.Content A text, a picture or files.
---@field text? string Wrapped; blank lines around it and the indentation that all lines have are left out.
---@field lines? integer At most, 1 to 10; otherwise 3. What is longer ends in dots.
---@field image? string As in `icon`. Whole and never larger than it is.
---@field width? integer Of the image, in pixels. Needed, so that nothing moves when it is there.
---@field height? integer

---@field files? string[] Whole paths. The title and subtitle stay, beside the icon of the first or a small picture of it. The row says
---when files are gone. All this is read when the row is in sight, and may take as long as it needs.

---@class glint.Row: glint.Action What the row itself says of an action is what Enter does.
---@field title string
---@field subtitle? string
---@field actionTitle? string What Enter does, in the list of actions; otherwise "Open".
---@field actions? glint.Action[] More, on the right arrow. Without one in the row, Enter does the first.
---@field icon? string An image: a file in the extension's folder, a whole path or an https address.
---@field iconOf? string A file or program, shown with its own icon.
---@field symbol? string An SF Symbol of the launcher's symbols.txt, or an emoji, a number or a few capitals.
---@field color? string "#rrggbb", shown in place of the icon.
---@field tag? string Up to four letters in a small pill in place of the icon, such as "adj". Not on tiles.
---@field content? glint.Content Shown large in place of the icon and title, and the row is as high as that needs. The subtitle then
---stands small below the accessory. The title is still used where the row has only a line, such as over its actions.
---@field pinned? boolean A small pin beside the accessory.
---@field accessory? string At the right end; on a tile a small label over the picture.
---@field info? string A line below its actions, for what there is to know about it.
---@field progress? number 0 to 1
---@field selected? boolean This row is selected first.
---@field preview? string|glint.Preview|false Beside the rows. false: that of its file does not open by itself.
---@field file? string What the row is. It gives the row its icon, its preview, "Open", "Show in Folder", "Copy Path" and what
---the extensions can do with files.
---@field learn? boolean Its file is remembered when an action of the row is done, and findFiles then gives it earlier.

---@class glint.Rows Also just a list of rows.
---@field columns? integer 1 to 12: shows them as tiles, this many beside each other, with their icon, symbol or color large.
---@field choices? glint.Choices
---@field [integer] glint.Row

---@class glint.Choices Ways to show the list, such as by what it is sorted, 2 to 5. They are a control beside the field; Tab takes
---the next one, Shift+Tab the one before. The list needs a row to have them.
---@field chosen? integer The one that counts now, from 1.
---@field [integer] { title: string, action: fun() } Short titles. The action keeps the choice; the list is asked again after it.

---Choices that keep themselves: `chosen` is the one that counts now, and the usual one again once the panel has closed. Made once,
---while init.lua runs, and given as `choices` with the rows.
---@param titles string[]
---@param usual? integer 1 when left out.
---@return glint.Choices
function glint.choices(titles, usual) end

---@class glint.Item Found by the search like a program.
---@field title string
---@field action fun(typed?: string) Gets what is typed when its key calls it.
---@field keepOpen? boolean The panel stays, for what shows how it goes in its pill.
---@field subtitle? string
---@field symbol? string
---@field iconOf? string
---@field words? string More words that find it.
---@field confirm? boolean Enter asks before it does it. Such an item can have no key.
---@field key? string A key for it in the panel, "ctrl+g" or "f5", as long as nothing else has it. The owner can change it.
---@field hotkey? string The same everywhere in Windows, "alt+shift+c".

---@class glint.About
---@field title? string
---@field subtitle? string
---@field symbol? string
---@field iconOf? string
---@field words? string More words that find it.
---@field key? string A key for it in the panel, "ctrl+g" or "f5", as long as nothing else has it. The owner can change it.
---@field hotkey? string The same everywhere in Windows, "alt+shift+c".

---@class glint.File
---@field path string
---@field name? string Of `list` and `info` only.
---@field folder boolean
---@field size number Bytes; 0 for a folder.
---@field time number As os.time.

---@class glint.Process
---@field id integer
---@field name string
---@field path string
---@field memory? number Bytes in RAM that only it has, as Task Manager shows; nil when Windows does not tell.

---@class glint.App
---@field id string For `uninstall`; of a Windows app its package's full name.
---@field title string
---@field version string
---@field publisher string
---@field folder string Empty when it is not known.
---@field icon string For `iconOf`; empty when there is none.
---@field command string That uninstalls it; empty for a Windows app.
---@field size number Bytes; 0 when it is not known.
---@field time number As os.time: when it was installed or updated; 0 when it is not known.
---@field package boolean A Windows app, from the Store or as good as.

---@class glint.Window
---@field id number
---@field title string
---@field program string Its path.
---@field minimized boolean

---@class glint.ClipboardEntry A text, a picture or files.
---@field id string
---@field text string Of a picture its size, "1920 × 1080"; of files their paths, one in each line.
---@field files? string[] The paths of copied files. They can be gone.
---@field image? string Of a picture: only for `icon`, `content` and `preview`, because the file is encrypted.
---@field width? integer Of a picture, in pixels.
---@field height? integer
---@field pinned boolean
---@field time number As os.time.

---@class glint.Answer
---@field ok boolean The status is 200 to 299.
---@field status integer
---@field body string

---@class glint.Call
---@field program string
---@field arguments? string[]
---@field input? string What it reads.
---@field folder? string Where it runs.
---@field line? fun(line: string) Gets each line as it is written; `output` stays empty then.
---@field terminal? boolean It writes to a terminal, which nobody sees: some programs tell their progress only there. Colors and such are
---left out, errors are among the output, and the progress that it tells the taskbar is a line of its own: "\27" and 0 to 100. `winget` is the example.

---@class glint.Activity A pill above the panel while the action runs, and until the panel closes after it has ended; what is left out stays as it was.
---@field title? string
---@field text? string
---@field details? string What the pill shows when it is opened: lines, "Name\tValue" for a name with a large value.
---@field open? boolean The pill opens by itself.
---@field progress? number 0 to 1
---@field file? string What came of it, to open.
---@field copy? string Such as a link: Enter copies it, also while the action runs.
---@field failed? boolean
---@field gone? boolean It is not shown any more, for work whose end is seen anyway.

---@class glint.Media
---@field app string Names the program for `controlMedia`.
---@field title string
---@field artist string
---@field album string
---@field picture? string An image file.
---@field playing boolean
---@field current boolean The one the media keys go to.
---@field told? number When the program last told its position, as os.time; most do on a pause.
---@field position number Seconds.
---@field duration number Seconds; 0 when it is not known.

glint = {}

---The extension's own folder.
---@type string
glint.folder = ""

---The owner's data folder, with config.lua and their own extensions.
---@type string
glint.dataFolder = ""

---What the owner's config.lua gives this extension: `glint.extension("name", { ... })`. Empty otherwise.
---@type table
glint.options = {}

---@class glint.Option
---@field title? string What the settings call it; otherwise its name.
---@field about? string A line below the title.
---@field default? boolean|number|string|string[] Also says which control it gets: a switch, a number, a text field, or a text
---field for a list with commas.
---@field min? number With `max` a number gets a slider.
---@field max? number
---@field step? number
---@field choices? (string|number|{ [1]: string|number, [2]: string })[] A menu; `{ "a", "Title" }` shows another text than the value.
---@field kind? "folder"|"file"|"color" For a text: a button that chooses one.
---@field action? fun() Makes it a button, which does this and has no value.
---@field label? string What is on that button.

---Something the owner can set for this extension: it shows in the settings, below the extension's row. Gives its value: what
---`config.lua` says, or what was set in the window, or `default`. Only while init.lua runs; after a change the extensions are
---loaded again, so the value can be kept in a local.
---@param name string
---@param option glint.Option
---@return any
function glint.option(name, option) end

---@class glint.Settings
---@field hotkey string|nil "alt+space", which opens the launcher.
---@field appearance "auto"|"light"|"dark"|nil
---@field glass "static"|"none"|nil
---@field tint string|nil Of the glass. All colors are "#rrggbb" or "#rrggbbaa", and nil where the usual one is used.
---@field highlight string|nil The selected row's.
---@field highlightText string|nil This one and those below count without glass.
---@field animations boolean|nil false: everything is in its place at once.
---@field blur integer|nil 0 to 100, of what is behind the panel.
---@field background string|nil
---@field text string|nil
---@field secondaryText string|nil
---@field border string|nil
---@field font string|nil
---@field width integer|nil 480 to 1000
---@field density "compact"|"normal"|"large"|nil
---@field radius integer|nil 0 to 24
---@field results integer|nil 1 to 20
---@field preview "auto"|"always"|"key"|nil When it opens by itself; "key": only with its key.
---@field previewFiles boolean|nil With "auto", in lists of files.
---@field previewText boolean|nil With "auto", in lists with a text or picture.
---@field remember integer|nil Seconds.
---@field updates boolean|nil Looks for a newer version, once a day at most.
---@field display "main"|"pointer"|"active"|nil
---@field position integer|nil 5 to 50: how far down the panel is, in percent of the display's height.
---@field editor string|nil
---@overload fun(): table<string, string|number|boolean> All of them, as a plain table.

---The launcher's settings as they are now, whoever gave them. Writing one changes it as the settings window does, and nil
---takes that change back; what config.lua says still counts before it. A wrong name or value is an error.
---`glint.settings = { width = 720 }` writes only what is in the table and leaves the others as they are.
---@type glint.Settings
glint.settings = {}

-- What it answers ----------------------------------------------------------------------------------------------------

---Answers "keyword ..." with rows. Nothing else is asked then.
---@param keyword string One word.
---@param about glint.About How the search shows it.
---@param handler fun(query: string): glint.Rows?
---@overload fun(keyword: string, handler: fun(query: string): glint.Rows?)
function glint.command(keyword, about, handler) end

---@param item glint.Item
function glint.item(item) end

---Sees everything that is typed and is not another extension's command.
---With `files` it finds files (rows with `file`): those whose name begins like the query then come above programs that match
---badly, which wait for them, half a second at most.
---@param handler fun(query: string): glint.Rows?
---@param about? { files?: boolean }
function glint.query(handler, about) end

---Shows rows when nothing is typed, below the owner's own. Asked each time the launcher opens; it has to be quick, or
---the rows come late.
---@param handler fun(): glint.Rows?
function glint.home(handler) end

---@class glint.Pill
---@field title string
---@field subtitle? string Only while no other pill is there.
---@field icon? string An image file, or an https address.
---@field iconOf? string A file or program whose icon it gets.
---@field symbol? string An SF Symbol, without an icon or until that is read.
---@field accessory? string Such as a time.
---@field progress? number 0 to 1
---@field action? fun() For a click on it. The panel closes, unless `keepOpen`.
---@field keepOpen? boolean
---@field query? string Put into the field by a click, instead of an action.
---@field actions? { title: string, symbol: string, action: fun() }[] Buttons, 4 at most; the panel stays, and the pill is asked again after each.
---@field expires? number As os.time. The next opening shows what was there before until the handler has answered, but not from this time on.

---Shows a pill above the panel, or none for nil. Asked when the panel opens, after its own buttons, and with `every` again after so many
---seconds (0.5 at least), only while the panel is open. One that fails is not asked again until the extensions are loaded anew.
---@param handler fun(opening: boolean): glint.Pill?
---@param about? { every?: number }
function glint.pill(handler, about) end

---Adds to the actions of every row that is a file or program: gets its path, whether it is a folder and whether it is a
---program that the search lists, and gives a row for each action.
---@param handler fun(path: string, folder: boolean, program: boolean): glint.Rows?
function glint.fileActions(handler) end

---The same for several files that were marked with Ctrl+Space.
---@param handler fun(paths: string[]): glint.Rows?
function glint.filesActions(handler) end

---Is called when something happens: the launcher has opened (after its first picture) or closed, or a program or an item was
---chosen, with its title. The launcher waits for none of them.
---@param event "open"|"close"|"choose"
---@param handler fun(title: string)
function glint.on(event, handler) end

---Shows rows before the query has ended, in place of those shown before.
---@param rows glint.Rows
function glint.show(rows) end

---Tells how far an action is. The first call makes a pill, each further one in the same action changes it, and it ends with the
---action. It goes on while the launcher is closed, and the owner can stop it, which also ends the program of `execute`.
---Only in an action, not while a query is answered.
---@param activity glint.Activity
function glint.activity(activity) end

---A notification of Windows.
---@param title string
---@param text? string
function glint.notify(title, text) end

---What all extensions offer: commands with their keyword, and items without one.
---@return { extension: string, keyword?: string, title: string, subtitle: string, symbol: string }[]
function glint.commands() end

---Waits. The files selected in Explorer or a program like it, which was in front; empty when there are none. What was copied
---before is on the clipboard again afterwards.
---@return string[]
function glint.selectedFiles() end

---Opens the launcher with what can be done with these files.
---@param paths string[]
function glint.showActions(paths) end

---Does what the item with this title does, of any extension, or opens the program with this name.
---@param title string
function glint.start(title) end

---Every key of the panel as it is now, the owner's own included.
---@return { shortcut: string, title: string }[]
function glint.keys() end

---Starts Glint anew. What extensions are doing ends. Not needed after a change of PATH: Glint follows those by itself.
function glint.restart() end

---Looks for a newer version of Glint and downloads it. A notification says what came of it; the owner chooses when to restart.
function glint.checkForUpdates() end

---Opens the settings window.
function glint.openSettings() end

---Opens the launcher with this in the field.
---@param text string
function glint.openWith(text) end

-- Files and programs --------------------------------------------------------------------------------------------------

---Opens a file, folder or address.
---@param target string
---@return boolean
function glint.open(target) end

---Opens files or folders in the editor: the one of `editor` in `glint.options`, or else the program Windows opens .lua
---files with.
---@param paths string|string[]
---@param line? integer For one file.
---@param editor? string Another one, as "code".
function glint.edit(paths, line, editor) end

---Selects a file in Explorer.
---@param path string
---@return boolean
function glint.showFile(path) end

---Starts a program.
---@param program string
---@param arguments? string|string[] A list is quoted as programs expect it.
---@param hidden? boolean Without a window.
---@return boolean
function glint.run(program, arguments, hidden) end

---The content of a file, with any path. nil and "missing" when there is none, or why it cannot be read.
---@param path string
---@return string?, string?
function glint.readFile(path) end

---Replaces a file in one step, so a crash leaves the old one. False when that is not possible.
---@param path string
---@param content string
---@return boolean
function glint.writeFile(path, content) end

---What a file or folder is; nil when there is none.
---@param path string
---@return glint.File?
function glint.info(path) end

---Makes a folder and those above it. True when it is there afterwards.
---@param path string
---@return boolean
function glint.makeFolder(path) end

---Moves or renames a file or folder. False when something is there already.
---@param from string
---@param to string
---@return boolean
function glint.move(from, to) end

---Puts a file or folder into the recycle bin; false where there is none.
---@param path string
---@return boolean
function glint.recycle(path) end

---Waits. Asks an SQLite file, which is only read, also while another program uses it. The rows are tables by the names of
---the columns; nil and why when it cannot be asked.
---@param file string
---@param question string With "?1" and so on for the values.
---@param values? string[]
---@return table<string, string|number>[]?, string?
function glint.database(file, question, values) end

---Waits. Runs a program without a window until it ends; nil and why when it does not start.
---@param call glint.Call
---@return { code: integer, output: string, errors: string }?, string?
function glint.execute(call) end

---What is in a folder; nil when it cannot be read.
---@param folder string
---@return glint.File[]?
function glint.list(folder) end

---Waits. Finds files and folders whose name has all the words, on all drives or in the folders. While the
---search is answered, those chosen before (`learn`) come first.
---@param text string
---@param count? integer 50 when left out, 1000 at most.
---@param folders? string[]
---@param kind? "all"|"files"|"folders"
---@return glint.File[]
function glint.findFiles(text, count, folders, kind) end

---Waits. How many bytes all that lies in each folder has, by the paths as they were given. What only links elsewhere or is only in
---the cloud does not count. Large folders take seconds.
---@param folders string[]
---@return table<string, number>
function glint.folderSizes(folders) end

---@param name "downloads"|"desktop"|"documents"|"pictures"|"videos"|"music"|"home"
---@return string?
function glint.userFolder(name) end

---@return glint.Process[]
function glint.processes() end

---Waits. How busy each process was during these seconds, by its id: `processor` and `graphics` from 0 to 1 of the whole PC, as in
---Task Manager. Those that did nothing are left out.
---@param seconds? number 0.5 when left out.
---@return table<integer, { processor: number, graphics: number }>
function glint.processUse(seconds) end

---Whether a program can be started by this name, as "git".
---@param name string
---@return boolean
function glint.hasProgram(name) end

---nil when the program is there. Otherwise the rows to return in place of the usual ones: one that installs it with winget.
---The list is asked again when that is done. Only in a query, a page or an action.
---@param program string As it is started, "yt-dlp".
---@param title string As the owner reads it.
---@param id string Its id for winget, "yt-dlp.yt-dlp".
---@return glint.Row[]?
function glint.missing(program, title, id) end

---Waits. What programs play, on each device, as in Windows' volume mixer.
---@return { id: string, process: integer, path: string, name: string, device: string, volume: number, muted: boolean, active: boolean, system: boolean }[]
function glint.audio() end

---Waits. Changes the volume, 0 to 1 of the device's, of those with these ids, or mutes them.
---@param ids string[]
---@param to { volume?: number, muted?: boolean }
---@return boolean
function glint.setAudio(ids, to) end

---Ends a process if it still has this name.
---@param id integer
---@param name string
---@return boolean
function glint.endProcess(id, name) end

---Waits. The installed programs and Windows apps, the latest first.
---@return glint.App[]
function glint.apps() end

---@class glint.StartupEntry
---@field kind "registry"|"once"|"policy"|"folder"|"task"|"package"
---@field name string
---@field place string Where it is written: the registry key, the file in the startup folder, the task's path, or the key of a Windows app.
---@field command string As it is written there; of a Windows app the name of what it starts.
---@field program string Its path; empty when it is not known.
---@field icon string For `iconOf`.
---@field everyone boolean For all users of the PC.
---@field on boolean Off is what Task Manager or the Task Scheduler has switched off.
---@field since number As os.time: when it was switched off; 0 when it is not known.
---@field stateKey string The registry key and value that keep whether it is on; empty for a task and for what cannot be switched.
---@field stateValue string
---@field missing boolean The program is gone.
---@field description string These three are what the program's file or the app's package says.
---@field publisher string
---@field version string
---@field trigger string Of a task: "At sign-in, after 30 s".
---@field elevated boolean The task runs as administrator.
---@field lastRun number As os.time; 0 when the task has never run.
---@field lastResult number Of the last run; 0 is good.

---Waits. What starts with Windows, except for tasks of Windows itself: what is on first, then by name.
---@return glint.StartupEntry[]
function glint.startupEntries() end

---Starts a program's own uninstaller. Not for a Windows app.
---@param id string
---@return boolean
function glint.uninstall(id) end

---The open windows, the front one first.
---@return glint.Window[]
function glint.windows() end

---@param id number
---@return boolean
function glint.showWindow(id) end

---@param id number
---@return boolean
function glint.closeWindow(id) end

-- Clipboard ----------------------------------------------------------------------------------------------------------

---@param text string
---@return boolean
function glint.copy(text) end

---Waits. Pastes what is on the clipboard, or this text, into the window the owner came from. When the
---panel stays open (`again`, `keepOpen`) that window gets the keys for a moment, and the panel then has them again.
---A text is on the clipboard only for that moment. false when it was not pasted.
---@param text? string
---@return boolean
function glint.paste(text) end

---The text on it.
---@return string
function glint.clipboard() end

---Waits. What was copied, the latest first: 300 at most, and all that are pinned. With a text only those that have it
---somewhere. nil when the history cannot be read.
---@param text? string
---@param kind? "all"|"text"|"pictures"|"files"
---@return glint.ClipboardEntry[]?
function glint.clipboardHistory(text, kind) end

---Waits. Puts an entry onto the clipboard again, which also makes it the latest. Files that are gone are left out.
---@param id string
---@return boolean
---@return "missing"? why When none of its files is there any more.
function glint.restoreClipboard(id) end

---@param id string
---@return boolean
function glint.deleteClipboard(id) end

---Pinned entries stay whatever the limits are.
---@param id string
---@param pinned boolean
---@return boolean
function glint.pinClipboard(id, pinned) end

---Removes all that are not pinned.
---@return boolean
function glint.clearClipboard() end

---Has Glint keep what is copied, also while it is closed. Only while init.lua runs; without this nothing is kept.
---@param count integer Entries at most.
---@param megabytes number At most, all together.
function glint.recordClipboard(count, megabytes) end

---Copies what is in an image file, as a screenshot is copied.
---@param path string
---@return boolean
function glint.copyPicture(path) end

---Copies files as Explorer does.
---@param paths string[]
---@return boolean
function glint.copyFiles(paths) end

---Waits. The picture on the clipboard, written to a file; nil when there is none.
---@return string?
function glint.clipboardPicture() end

---Waits. The text selected in the window the owner came from; nil when there is none.
---@return string?
function glint.selectedText() end

-- Screen and media ----------------------------------------------------------------------------------------------------

---Waits for a click anywhere and gives the color there, "#rrggbb"; nil after Escape. Not with `keepOpen`.
---@return string?
function glint.pickColor() end

---Waits until a part of the screen is chosen, as with Win+Shift+S. It is on the clipboard too. nil after Escape. Not with
---`keepOpen`.
---@return string? file
function glint.captureRegion() end

---Waits. The text in a picture, line by line, read by Windows on this PC.
---@param file string
---@return string?
function glint.textInPicture(file) end

---Waits. What programs play, as Windows shows it with its volume.
---@return glint.Media[]
function glint.media() end

---Waits.
---@param app string
---@param action "toggle"|"next"|"previous"|"stop"|"seek"
---@param seconds? number For "seek".
---@return boolean
function glint.controlMedia(app, action, seconds) end

---Waits. Goes to the window of a program that plays, the one with this title if there are several. Without a window it is started again,
---which shows that of a player in the tray.
---@param app string As `glint.media` names it.
---@param title? string
---@return boolean
function glint.openPlayer(app, title) end

-- Web, time and data --------------------------------------------------------------------------------------------------

---Waits. nil and why when there is no answer.
---@param address string
---@param request? { method?: string, body?: string, headers?: table<string, string> }
---@return glint.Answer?, string?
function glint.fetch(address, request) end

---Waits.
---@param seconds number
function glint.wait(seconds) end

---Reads JSON; nil when it is none.
---@param json string
---@return any
function glint.decode(json) end

---"3.4 MB", "128 GB"
---@param bytes number
---@return string
function glint.size(bytes) end

---How long ago it was: "now", "5 min", "3 h", "2 d", or the day, "3 Nov".
---@param time number As os.time.
---@return string
function glint.age(time) end

---Writes JSON.
---@param value any
---@return string
function glint.encode(value) end

---The same with more to it: local json = require("json"). A json.lua of the extension's own comes before it.
---@class json
---@field null lightuserdata Written as null; also what decode can give for one.
---@field decode fun(text: string, null?: any): any, string? The value, or nil and where the text is wrong. null is what stands for a null, nil without it.
---@field encode fun(value: any, indent?: integer|string): string With an indent (spaces, or a text) every value has a line of its own.

---What `save` kept the last time; nil before that.
---@return any
function glint.load() end

---Keeps a value, as JSON in the data folder.
---@param value any
---@return boolean
function glint.save(value) end
