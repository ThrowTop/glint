# Extensions

They replace Flow Launcher's plugins, are written in Lua and run by LuaJIT (`src/lua/extension_host.h`). What they can
call is in `extensions/launcher.d.lua`, which also gives editors completion. Each one in `extensions` is an example: `kill`
for a list, `folders` for pages, `currency` for the web, `youtube` for work that goes on while the launcher is closed.

```lua
-- "greet name" says hello. The settings window shows this comment, up to an empty line.
launcher.command("greet", { title = "Greet", symbol = "smiley" }, function(query)
    return {
        { title = "Hello " .. query, action = function() launcher.copy("Hello " .. query) end },
    }
end)
```

- An extension is a folder with an `init.lua`, beside the launcher or in `extensions` in the data folder. One there
  replaces one of the same name that came with the launcher.
- `launcher.command` registers a keyword, which then answers alone once a space follows it; `launcher.query` sees everything
  else that is typed; `launcher.item` is found like a program.
- `launcher.fileActions` adds actions to every row that is a file, whoever made it. A row names its file in `file` and gets
  its icon, preview and the usual actions with it.
- `launcher.filesActions` does it for several files, marked with Ctrl+Space.
- `launcher.home` gives rows for the empty panel. It is asked while the panel is open only, so its rows come a moment later.
- `launcher.start` does what the launcher finds by a title and `launcher.set` changes its settings (`launcher.get`
  reads them), so an item in `config.lua` can do several things at once.
- `require("json")` is built in: our own reader and writer in C++ (`src/lua/json.cpp`), about 260 MB/s and 340 MB/s.
- `launcher.on` is told when the launcher opens or closes and what is chosen, such as another look in the evening. Without
  such a function in any extension nothing is sent.
- `config.lua` can use all of these too, for what is not worth a folder of its own.
- They return rows as data. The launcher draws them, so they all look alike. With `columns` they are tiles, up to 12 beside
  each other; their pictures can be files or https addresses.
- An action does something, or opens a page: a list with a field of its own, on top of the one before.
- They run on one thread, and the window never waits for it. Each query and action is a coroutine: what waits (web, programs,
  files) lets the others go on. Programs show at once; an extension's rows come in below and never move the selected row.
- Each query has a number. Typing on gives up the work for the older one, and rows for it are thrown away.
- Each extension has its own Lua state. All are loaded in the background at the start, because running `init.lua` is what
  tells the keywords. One that fails is reported and the others work.
- `ext` lists them all, makes a new one, installs from GitHub, updates and removes; `lua` tries out a line; `?` lists every command.
- After a change to a file they are loaded again on the next opening. That ends what they were doing, downloads too.
- Nothing runs while the launcher is closed, except an action that the owner started and that is not done.
- Limits: 5 s of Lua to load, 1 s to answer and 10 s for an action, each time without waiting. LuaJIT is built with
  `LUAJIT_ENABLE_CHECKHOOK`, so they also stop loops it has compiled. Nothing can stop a C function called through FFI; the
  others then wait for it.
- Extensions are trusted like programs: LuaJIT's FFI can call anything in Windows. The launcher is not elevated, so
  neither are they.
- What is typed goes to a web service only for a command that says so; the row "Search Google" sends nothing until Enter.
