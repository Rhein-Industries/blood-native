# Notes for contributors

Read [CONTRIBUTING](../../CONTRIBUTING.md) first: it says how to set up, check and propose a change. These pages
say how the library is built. Read the one for the part you change.

| Page | Read it when you |
|---|---|
| [Architecture](../architecture.md) | start here: the parts, and how an update travels through them |
| [Repository map](repository-map.md) | look for something |
| [Blood for contributors](blood.md) | write Blood for the first time, or meet an error you do not understand |
| [Components](components.md) | add or change something in `base/` |
| [Hosts](hosts.md) | work on a platform, or on the buffer between core and host |
| [Porting from nsh](porting.md) | bring over something nsh has |
| [Writing docs](writing-docs.md) | change a page or a sample |

## What the parts may do

- `native` and the packages it is made of have no platform code, read no clock and no files, and keep no global state. The
  time is `env.now`.
- A host holds no app state. It shows what it is told and reports what the user does.
- A model package never draws. `base` draws and has little logic of its own.
- Behavior that every platform shares is decided in the core or in a model, not in each host.
