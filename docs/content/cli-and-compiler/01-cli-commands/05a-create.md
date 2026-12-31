---
title: "Create a project from an example"
---

`cp3 create` copies a bundled project into a directory you control. Choose `hello-world` for a program with a single entry point or `server-multithreaded` for a server with a parent process and worker entry files.

## Copy and run an application

```sh
cp3 create hello-world readings
cd readings
cp3 check
cp3 run
```

The first argument identifies the example. The second gives the destination relative to your current directory. CP3 uses the final directory name, `readings`, as the name in the copied `config/package.json`. The entry file and its imports stay together. Editing the copy leaves the installed example unchanged.

## Inspect a server project

```sh
cp3 create server-multithreaded services/status
cd services/status
cp3 check
```

Open `config/package.json` and follow `main` to the parent program. A worker entry is a separate source file loaded by the parent. [HTTP worker clusters](/standard-library/25-concurrency/06-http-worker-clusters/) explains which work each entry performs. Run the parent with `cp3 run` when you want the server to listen for requests.

## Destination rules

The destination must stay inside the current directory and must be absent or empty. An absolute path, a path that escapes the directory, or a destination containing project files fails before the copy. Choose a new directory to preserve an existing project.

The copy omits generated directories such as `.cp3`, `build` and `node_modules`. CP3 builds the copy using its own project paths. Use [`init`](./05-init.md) when you want to choose the project type, description and author yourself.
