# Profile contexts

`ProfileManager` owns UI-side `ProfileContext` objects keyed by the canonical
identity supplied by the Hub. Named profiles use their canonical data directory;
custom-path and temporary profiles use the identity returned by their Hub. Names
are display metadata, so two custom profiles with the same name remain distinct.
Duplicate identities are rejected, and registering additional contexts preserves
the first context's address and its role as the startup profile.

A context owns its settings, Hub connection, history, bookmarks, autocomplete,
normal and private session stores, favicon stores, and browser-owned pages.
Private stores are lazy and resetting one context's private session does not
affect another. Pages and bookmark observers are destroyed before their stores.
The application continues to own QApplication, the event loop, platform
integration, windows, and application actions.

Startup registers the context after the Hub returns its identity, before
initializing the stores. The UI never obtains the profile from the Hub's
process-local `WebView::Application` singleton in separate-Hub builds. In-process
Hub builds register the context while creating platform actions instead.
Early exits such as `--help` may have no registered context.

Application's compatibility accessors remain pinned to the startup context.
Registering a context only allocates its ownership container: it does not launch
a Hub, initialize its stores, or switch a window. Existing profile-circle clicks
still open another window. Settings persistence captures its owning context
rather than resolving a global connection when the callback runs.

Before enabling multiple live profiles, tabs, RemoteView, HubConnection's global
lookup, asynchronous callbacks, and window actions must receive explicit profile
contexts. Each additional context will also need its own initialization and
shutdown path. Global view-ID registries and downloads still require connection
scoping. Do not make the compatibility accessors follow the selected circle;
background events must always retain their originating profile.

The registry and private-session isolation tests live in
`tests/ProfileManager.cpp` and run in the existing `TestUIQt` target:

```sh
cmake --build ladybird/Build/release --target ladybird TestUIQt
ladybird/Build/release/bin/TestUIQt '*profile*'
```
