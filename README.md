# WinUI theme for T3 Code

A Windows 11 / WinUI 3 (Fluent) theme for [T3 Code](https://github.com/pingdotgg/t3code) on web and desktop, with dark and light variants.

<table>
  <tr>
    <th>Variant</th>
    <th>Home</th>
    <th>Chat</th>
    <th>Diff</th>
    <th>Settings</th>
  </tr>
  <tr>
    <th>WinUI</th>
    <td><a href="screenshots/home.png"><img src="screenshots/home.png" alt="Home"></a></td>
    <td><a href="screenshots/chat.png"><img src="screenshots/chat.png" alt="Chat"></a></td>
    <td><a href="screenshots/diff.png"><img src="screenshots/diff.png" alt="Chat with the diff panel open"></a></td>
    <td><a href="screenshots/settings.png"><img src="screenshots/settings.png" alt="Settings"></a></td>
  </tr>
  <tr>
    <th><a href="#mica-variant-windows-11">WinUI Mica</a></th>
    <td><a href="screenshots/home-mica.png"><img src="screenshots/home-mica.png" alt="Home, Mica variant"></a></td>
    <td><a href="screenshots/chat-mica.png"><img src="screenshots/chat-mica.png" alt="Chat, Mica variant"></a></td>
    <td><a href="screenshots/diff-mica.png"><img src="screenshots/diff-mica.png" alt="Chat with the diff panel open, Mica variant"></a></td>
    <td><a href="screenshots/settings-mica.png"><img src="screenshots/settings-mica.png" alt="Settings, Mica variant"></a></td>
  </tr>
</table>

## Install

1. Copy the contents of [`winui.json`](winui.json).
2. In T3 Code, open **Settings → Appearance** and choose **Add theme**.
3. Paste it under **Theme JSON** and choose **Add theme**.

Or, from a clone of this repo on the machine running T3 Code:

```bash
t3 theme set winui.json
```

The theme uses custom CSS, so it needs a recent version of T3 Code. Parts of it rely on T3 Code internals and may need updating after a release.

## Mica variant (Windows 11)

[`winui-mica.json`](winui-mica.json) drops the solid base color so the window's real Mica backdrop shows through the sidebar, title bar and chat, the way Windows apps look. Content panes keep WinUI's translucent layer; menus and dialogs stay solid.

T3 Code paints an opaque window background, so this variant needs the [`t3code-mica`](windhawk/t3code-mica.wh.cpp) [Windhawk](https://windhawk.net) mod. The mod changes T3 Code's window setup in memory as it starts (transparent background color, Electron's `backgroundMaterial`), without touching any installed files. Without the mod, the variant shows black where Mica should be.

1. In Windhawk, choose **Create a new mod**, paste [`windhawk/t3code-mica.wh.cpp`](windhawk/t3code-mica.wh.cpp), then **Compile** and **Enable** it.
2. Install the theme: `t3 theme set winui-mica.json`.
3. Restart T3 Code.

## Development

Edit the styles in [`src/theme.css`](src/theme.css) and the name and colors in [`src/theme.json`](src/theme.json), and the Mica overrides in [`src/mica.css`](src/mica.css), then build `winui.json` and `winui-mica.json`:

```powershell
./build.ps1
```

## License

[MIT](LICENSE)
