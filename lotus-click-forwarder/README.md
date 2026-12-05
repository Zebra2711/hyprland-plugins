# Lotus Hyprland click forwarder

A small Hyprland plugin that lets fcitx5-lotus see pointer clicks on Wayland
**without** the addon joining the `input` group, without udev rules, and
without `/dev/uinput`.

Hyprland already owns the input devices, so the plugin listens to its public
mouse-button event and forwards each press as one byte over the abstract socket
`lotussocket-<user>-clickSocket`. The addon binds that socket and treats the
byte as a passive click hint. The plugin never consumes, grabs or injects the
event; Hyprland handles the click normally.

## Why a plugin

A normal Wayland client only receives pointer events for the surface under the
pointer. Clicking inside the focused text field moves the caret but does not
change focus, so the addon cannot see it through fcitx5 focus events. Reading
`/dev/input/event*` directly needs the `input` group or an ACL. A compositor
plugin avoids both.

## Build and install

The layout follows the official
[`hyprwm/hyprland-plugins`](https://github.com/hyprwm/hyprland-plugins) repo:
`main.cpp`, `globals.hpp`, `Makefile`, and `CMakeLists.txt` in the plugin
directory, with a root `hyprpm.toml` entry.

Using hyprpm from the repository that contains this plugin:

```sh
# In fcitx5-lotus:
hyprpm add https://github.com/LotusInputMethod/fcitx5-lotus

# Or, after applying hyprland-plugin/hyprland-plugins.patch to the official
# plugin repo:
hyprpm add https://github.com/hyprwm/hyprland-plugins

hyprpm enable lotus-click-forwarder
```

Manual build. Set `PLUGIN_DIR` to `hyprland-plugin` in fcitx5-lotus, or to
`lotus-click-forwarder` after applying the patch to hyprland-plugins:

```sh
PLUGIN_DIR=hyprland-plugin
make -C "$PLUGIN_DIR" all
hyprctl plugin load "$PWD/$PLUGIN_DIR/lotus-click-forwarder.so"
```

or with CMake:

```sh
cmake -S "$PLUGIN_DIR" -B "$PLUGIN_DIR/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "$PLUGIN_DIR/build" --parallel
hyprctl plugin load "$PWD/$PLUGIN_DIR/build/liblotus-click-forwarder.so"
```

`hyprctl plugin load` only lasts for the current Hyprland session. To load the
plugin automatically, add the same command to `exec-once` or use `hyprpm`.

The addon must be running before clicks are delivered. If it is not, clicks are
dropped and the plugin retries at most once per second.

## Notes

- The plugin observes every pointer button press, matching the X11 XInput2 and
  libinput watchers. The addon decides what a click means.
- `LOTUS_SOCKET_NAMESPACE` is honored, so test or alternate sessions can use a
  different socket namespace.
- This plugin is Hyprland-only. Other compositors can keep using the in-process
  libinput watcher (with `input` group access) or the X11 XInput2 watcher.
