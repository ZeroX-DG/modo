import configparser
import json
import os
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile


def run_case(shutdown):
    with tempfile.TemporaryDirectory(prefix="modo-profile-window-") as directory:
        root = Path(directory)
        environment = os.environ.copy()
        environment.pop("MODO_PROFILE_WINDOW_SIGNAL_SHUTDOWN", None)
        environment.pop("MODO_PROFILE_WINDOW_RESTORE", None)
        if shutdown == "signal":
            environment["MODO_PROFILE_WINDOW_SIGNAL_SHUTDOWN"] = "1"
        for variable, folder in [("XDG_DATA_HOME", "data"), ("XDG_CONFIG_HOME", "config"), ("XDG_CACHE_HOME", "cache"), ("XDG_RUNTIME_DIR", "runtime"), ("TMPDIR", "tmp")]:
            path = root / folder
            path.mkdir(mode=0o700)
            environment[variable] = str(path)
        window_settings = root / "config" / "Modo" / "Window.ini"
        window_settings.parent.mkdir()
        window_settings.write_text("[sidebar]\nexpandedWidth=260\n")
        for name, legacy_width, interface_theme, color_theme in [("work", 200, "light", "harbor"), ("personal", 390, "dark", "cherry")]:
            (root / "data" / "Ladybird" / "Profiles" / name).mkdir(parents=True)
            profile_config = root / "config" / "Ladybird" / "Profiles" / name
            profile_config.mkdir(parents=True)
            settings = {
                "restorePreviousSession": True,
                "tabs": {
                    "verticalTabsEnabled": False,
                    "verticalTabsPosition": "right",
                    "verticalTabsExpandedWidth": legacy_width,
                },
                "appearance": {"interfaceTheme": interface_theme, "colorTheme": color_theme},
            }
            (profile_config / "Settings.json").write_text(json.dumps(settings))
        result = subprocess.run([sys.argv[1], "--profile", "work"], env=environment, capture_output=True, text=True, timeout=45)
        print(result.stdout)
        print(result.stderr, file=sys.stderr)
        assert result.returncode == 0, f"Profile window integration failed ({result.returncode})"
        preferences = configparser.ConfigParser()
        preferences.read(window_settings)
        assert preferences.getint("sidebar", "expandedWidth") == 330
        for name, space_names in [("work", ["work", "Project"]), ("personal", ["personal"])]:
            with sqlite3.connect(root / "data" / "Ladybird" / "Profiles" / name / "Sessions.db") as database:
                assert database.execute("PRAGMA quick_check").fetchone()[0] == "ok"
                assert database.execute("SELECT clean_exit FROM SessionLifecycle WHERE id = 1").fetchone()[0] == 1
                sessions = database.execute(
                    "SELECT Spaces.name, count(SessionTabs.id) FROM Spaces "
                    "JOIN SessionTabs ON SessionTabs.session_id = Spaces.window_id "
                    "GROUP BY Spaces.id ORDER BY Spaces.sort_order"
                )
                assert list(sessions) == [(space_name, 2) for space_name in space_names]
                if name == "work":
                    project_tabs = database.execute(
                        "SELECT active_url, pinned FROM SessionTabs "
                        "JOIN Spaces ON Spaces.window_id = SessionTabs.session_id "
                        "WHERE Spaces.name = 'Project' ORDER BY tab_ordinal"
                    )
                    assert list(project_tabs) == [("data:text/html,Project", 1), ("data:text/html,Notes", 0)]
        print(f"PASS: both profiles save their tabs and record a clean {shutdown} shutdown")

        environment.pop("MODO_PROFILE_WINDOW_SIGNAL_SHUTDOWN", None)
        environment["MODO_PROFILE_WINDOW_RESTORE"] = "1"
        environment["MODO_PROFILE_WINDOW_PERSONAL_ID"] = str((root / "data" / "Ladybird" / "Profiles" / "personal").resolve())
        try:
            restored = subprocess.run([sys.argv[1], "--profile", "work"], env=environment, capture_output=True, text=True, timeout=45)
        except subprocess.TimeoutExpired as error:
            if error.stdout:
                sys.stdout.buffer.write(error.stdout)
            if error.stderr:
                sys.stderr.buffer.write(error.stderr)
            raise
        print(restored.stdout)
        print(restored.stderr, file=sys.stderr)
        assert restored.returncode == 0, f"Space restore integration failed ({restored.returncode})"

for shutdown in ["quit", "signal"]:
    run_case(shutdown)
