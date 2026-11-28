# Profile contexts

`ProfileManager` owns UI-side `ProfileContext` objects keyed by the canonical
identity supplied by the Hub. Named profiles use their canonical data directory;
custom-path and temporary profiles use the identity returned by their Hub. Names
are display metadata, so two custom profiles with the same name remain distinct.
Duplicate identities are rejected, and registering additional contexts preserves
the first context's address and its role as the startup profile.

A context owns its settings, Hub connection, history, bookmarks, autocomplete,
normal and private session stores, favicon stores, browser-owned pages, UI actions,
downloads, picture-in-picture windows, and external-URL handlers.
Private stores are lazy and resetting one context's private session does not
affect another. Pages and bookmark observers are destroyed before their stores.
The application continues to own QApplication, the event loop, platform
integration, and the top-level browser windows.

Startup registers the context after the Hub returns its identity, before
initializing the stores. The UI never obtains the profile from the Hub's
process-local `WebView::Application` singleton in separate-Hub builds. In-process
Hub builds register the context while creating platform actions instead.
Early exits such as `--help` may have no registered context.

Windows, tabs, content views, toolbar and bookmark controls, location editors,
and suggestion providers receive an explicit context. A tab retains its context
when moved, and moving tabs between different profiles is rejected. View IDs are
looked up within their context rather than in a process-wide map.

Each Hub connection binds to one context after initialization. Incoming view
messages, settings changes, browser-owned page messages, and download updates
are dispatched through that connection's context. Dialog replies, prepared-close
completion, autocomplete cancellation, geolocation, translation, and spelling
callbacks retain weak references to the originating connection. Context menus
and deferred external-URL callbacks retain weak references to the originating
view, so closing it cannot redirect an action to a reused ID or another profile.

Hub-originated window and tab creation carries its profile to the window lookup
and new-window factory. Window selection matches both profile and privacy.
Picture-in-picture IDs, external-handler IDs, download IDs, request IDs, and
prepared-close IDs are scoped to their context or connection. Native resize
waits and edit/debug actions use the view or action owner's connection.
Closed-session window IDs are matched within their profile. Private-session
reset checks only that profile's windows, and a generation guard drops replies
from an earlier canceled reset.

`ProfileWindow` owns one native window and a stack of `BrowserWindow` workspaces.
Each workspace keeps its own tabs, sidebar, toolbar, profile context, and session
window ID. Workspaces are keyed within the frame by space ID. Each profile has
a default space, and additional spaces in the same profile share its context
and Hub. The sidebar's emoji buttons activate a space in the current frame or
focus its existing frame. Ordinary windows have independent sessions.
The selected profile's UI rebinds the shared keyboard actions, while background
views and asynchronous replies keep their original context. Window movement,
geometry, fullscreen, and native activation belong to the frame. Closing the
frame checks every workspace; quitting saves all loaded profiles' stores.

The sidebar reads saved space names from unloaded named profiles with a
read-only connection. Selecting one of those spaces starts its profile's
Hub, registers its context, and restores the selected space. Later selections
reuse the context. Each loaded Hub remains alive while the UI is running.

Each profile's Sessions database saves space IDs, names, order, and a link to the
space's window session. The migration assigns the most recently active legacy
window to the default space and preserves other sessions as ordinary windows.
When a profile starts the application, its default space and ordinary windows
follow the launch restore policy. Additional spaces restore on selection.
Closing a native frame leaves its spaces available to reopen. The existing
session restore setting still controls which tabs survive a restart. Private
spaces use the profile's in-memory private store.

Profiles already owned by a different UI process cannot be imported. The loader
uses `--require-profile-owner` so a click fails with an explanation instead of
forwarding the request to another process and opening a new window. Close the
other process before loading that profile in this window. The current implementation
requires the separate-Hub build used on macOS and Linux.

Application's compatibility accessors stay pinned to the startup context.
Settings persistence captures its owning context rather than resolving a global
connection when the callback runs. Do not make compatibility accessors follow the
selected circle; background events must retain their originating profile.

Per-profile crash recovery, an aggregate Task Manager, and OS notification routing
remain later lifecycle work. Hub loss still ends the UI, as it did for the
single-profile browser. The Task Manager and OS notification backend retain their
startup-profile routing.

The registry and private-session isolation tests live in
`tests/ProfileManager.cpp`. `tests/ProfileRouting.cpp` tests overlapping request
IDs across real IPC connection objects, profile-specific autocomplete
cancellation, and overlapping download IDs. Both run in `TestUIQt`:

```sh
cmake --build ladybird/Build/release --target ladybird TestUIQt
ladybird/Build/release/bin/TestUIQt --suite ProfileManager
ladybird/Build/release/bin/TestUIQt --suite ProfileRouting
```

The native integration test switches spaces in the expanded sidebar and compact
rail, checks that both Hubs stay connected, and opens Settings in the selected
profile. It creates spaces in both profiles, renames one, and exercises both
choices in the delete confirmation. Its runner isolates browser data, verifies
both shutdown paths, and relaunches to check tab order, pin state, and the active
tab after switching into a restored space. Run it on a desktop session:

```sh
cmake --build ladybird/Build/release --target TestProfileWindow
python3 tests/run-profile-window.py ladybird/Build/release/bin/Modo.app/Contents/MacOS/TestProfileWindow
```

On Linux, use `ladybird/Build/release/bin/TestProfileWindow` as the executable.
