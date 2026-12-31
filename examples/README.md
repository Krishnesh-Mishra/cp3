# CP3 starters

Run either command with CP3 installed and `cp3c` on your PATH.

| Starter | Create a project |
| --- | --- |
| [Hello World](hello-world/) | `cp3c create hello-world my-app` |
| [Multi-threaded HTTP server](server-multithreaded/) | `cp3c create server-multithreaded my-server` |

Open the new folder and follow its README. CP3 generates its local build files when you run the project.

Both starters keep project identity, build profiles, custom scripts and the dependency graph in `config/`. Use `cp3c config check` after editing them. Run `cp3c config show` to inspect the output path for the selected profile.
