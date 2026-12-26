# Extensions

They replace Flow Launcher's plugins, are written in Lua and run by LuaJIT (`src/lua/extension_host.h`). What they can
call is in `extensions/launcher.d.lua`, which also gives editors completion; `extensions/kill` is an example.

```lua
launcher.command("kill", function(query)
    return {
        { title = "cs2.exe", subtitle = "1.2 GB", action = function() end },
    }
end)
```

- An extension is a folder with an `init.lua`, beside the launcher or in `extensions` in the data folder. One there
  replaces one of the same name that came with the launcher.
- `launcher.command` registers a keyword, which then answers alone; `launcher.query` sees everything else that is typed.
- It returns rows as data: title, subtitle, icon, actions. The launcher draws them, so they all look alike.
- Lua runs on its own thread and the window never waits for it. Programs show at once; an extension's rows come in below
  and never move the selected row.
- Each query has a number. Typing on gives up the work for the older one, and rows for it are thrown away.
- Each extension has its own Lua state. All are loaded in the background at the start, because running `init.lua` is what
  tells the keywords. One that fails is reported and the others work.
- After a change to a file they are loaded again on the next opening.
- Nothing runs while the launcher is closed: no timers in the API, and the thread sleeps.
- Limits: 5 s to load, 1 s to answer, 10 s for an action. LuaJIT is built with `LUAJIT_ENABLE_CHECKHOOK`, so they also
  stop loops it has compiled. Nothing can stop a C function called through FFI; the others then wait for it.
- Extensions are trusted like programs: LuaJIT's FFI can call anything in Windows. The launcher is not elevated, so
  neither are they.

## Not built

Web requests, programs' output and other slow things without holding up the other extensions: they share one thread now.
