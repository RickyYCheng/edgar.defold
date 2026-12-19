# Asset Portal

![Edgar for Defold](thumbnail.png)

[Submit an asset](https://defold.com/submit_asset/) · [Asset Portal repository](https://github.com/defold/asset-portal) · [Library manual](https://defold.com/manuals/libraries/)

## Listing details

| Field | Suggested value |
| --- | --- |
| Name | Edgar |
| Author | RickyYCheng |
| Project URL | [RickyYCheng/edgar.defold](https://github.com/RickyYCheng/edgar.defold) |
| Library URL | [Branch ZIP](https://github.com/RickyYCheng/edgar.defold/archive/refs/heads/main.zip). Prefer a tested release tag for the public listing. |
| License | [MIT](../LICENSE) |
| Tags | Mechanics, Bindings |
| Thumbnail | [900 × 600 PNG](https://raw.githubusercontent.com/RickyYCheng/edgar.defold/main/portal/thumbnail.png) |
| Intended platforms | Android, iOS, macOS, Windows, Linux, HTML5. Confirm each target for the release being listed. |

### Description

> Generate 2D dungeon layouts from a graph of rooms and connections. Define rectangular or custom orthogonal rooms, choose door shapes and sockets, add corridors, and pin important rooms in place. Use a seed to replay a layout. Run the C++17 generator from Lua in one call or spread a search over multiple frames with a coroutine. The result includes room outlines, transforms and matching doors for your own tilemap or game objects. Based on Edgar-DotNet by Ondřej Nepožitek.

## Distribution

The Portal lists project metadata and a library URL. Defold downloads the dependency ZIP when a developer fetches libraries. The user can pin a tested tag by replacing `refs/heads/main.zip` with `refs/tags/<tag>.zip` in the GitHub archive URL. No separate binary download is required.

- [game.project](../game.project) exposes only `edgar` through `[library] include_dirs`.
- [.gitattributes](../.gitattributes) uses [export-ignore](https://git-scm.com/docs/gitattributes#_creating_an_archive) to restrict source archives to `LICENSE`, `game.project` and the necessary extension files. This includes the manifest, headers, C++ sources, Lua helper and completion metadata.
- [.gitignore](../.gitignore) keeps local output out of version control. [.defignore](../.defignore) hides development and promotional files from [Defold project discovery](https://defold.com/manuals/project-defignore/).
- A checkout includes the example, tests, documentation, [icon](../icon.svg), [editable cover](cover.svg) and PNG. The dependency ZIP excludes them. Use the raw HTTPS PNG URL for the listing. SVG is the source artwork.

Before submission, [test the release](../docs/testing.md), fetch the pinned archive from a separate project and run the example. Open the Portal submission form and review the prefilled GitHub issue before submitting it. The thumbnail may also be attached directly to the issue.
