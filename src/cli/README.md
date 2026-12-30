# EZSpecCam CLI

Headless camera control via command-line interface. Stateless — each run connects, configures, captures, and disconnects.

## Quick Start

```bash
# List available cameras
ezspeccam --list

# Show all parameters for a camera
ezspeccam --camera mock-001 --list-params

# Capture 3 frames as TIFF to ./output/
ezspeccam --camera mock-001 --frames 3 --output ./output

# Capture with custom parameters
ezspeccam --camera mock-001 --set exposure=500 --set gain=5.5 --frames 5
```

## Options

### Camera

| Option | Description |
|--------|-------------|
| `--list` | Enumerate all available cameras and exit |
| `--camera <id>` | Camera ID to connect to (required for all other operations) |
| `--list-params` | Print all parameters as a table with current values, allowed values/ranges, flags, and descriptions. Exit after listing. |

### Parameters

| Option | Description |
|--------|-------------|
| `--set <name>=<value>` | Set a camera parameter. Repeatable. Values are auto-parsed as double, integer, or string. Values outside the parameter's valid range are auto-clamped to the nearest valid value, with a warning printed to stderr. |

### Capture

| Option | Default | Description |
|--------|---------|-------------|
| `--frames <n>` | `1` | Number of frames to capture |
| `--output <dir>` | `.` | Output directory (created if missing) |
| `--format <fmt>` | `tiff` | Output format: `tiff` or `csv` (unknown values fall back to `tiff` with a warning) |
| `--prefix <str>` | `""` | Filename prefix |
| `--suffix <str>` | `""` | Filename suffix |

### Sequence

| Option | Description |
|--------|-------------|
| `--sequence <file>` | Run an event sequence from a JSON file (see below) |

### General

| Option | Description |
|--------|-------------|
| `--help`, `-h` | Print help |
| `--version`, `-v` | Print version |

## Output Files

Filenames follow the convention (underscores auto-inserted):

```
[{prefix}_]img_{yyyyMMdd_hhmmss_zzz}_{tag}[_{suffix}].{ext}
```

`{tag}` is a four-symbol hash of the frame's timestamp and frame number. It is
there because a driver can deliver frames faster than one per millisecond — at
1024×1 a frame is 2 KB and a cached burst arrives back-to-back — and two frames
sharing a millisecond stamp would otherwise overwrite each other with no error.

| `--prefix` | `--suffix` | Result |
|------------|------------|--------|
| (none) | (none) | `img_20260602_143021_550_9f2a.tiff` |
| `test` | (none) | `test_img_20260602_143021_550_9f2a.tiff` |
| (none) | `cooled` | `img_20260602_143021_550_9f2a_cooled.tiff` |
| `test` | `cooled` | `test_img_20260602_143021_550_9f2a_cooled.tiff`

### Metadata JSON

A `_metadata.json` sidecar is **always** written alongside each image. The original 2D
image is the source of truth; spectrum can be re-derived from the original + the row
range recorded in `softwareSettings`.

```json
{
    "cameraId": "mock-001",
    "timestamp": 1780368436772000,
    "frameNumber": 1,
    "parameters": {
        "exposure": 100,
        "gain": 1,
        "cooling_sensor_temp": 25,
        ...
    },
    "softwareSettings": {}
}
```

## Event Sequences

For workflows requiring multiple configurations or stabilized conditions, use `--sequence` with a JSON file.

### Format

> **Note:** A legacy `save_metadata` field is accepted inside both `settings` and per-step `capture` blocks but is silently ignored — a `_metadata.json` sidecar is **always** written alongside each image.

```json
{
  "settings": {
    "output": "./data",
    "format": "tiff",
    "prefix": "run1_",
    "suffix": ""
  },
    "steps": [
        {
            "configure": {
                "exposure": 100,
                "gain": 1.0
            }
        },
        {
            "capture": {
                "frames": 10,
                "output": "./data/room_temp"
            }
        },
        {
            "configure": {
                "cooling_enabled": true,
                "cooling_target_temp": -20
            }
        },
        {
            "wait_stable": {
                "parameter": "cooling_sensor_temp",
                "target": -20.0,
                "tolerance": 0.1,
                "window_sec": 30,
                "timeout_sec": 600
            }
        },
        {
            "capture": {
                "frames": 100,
                "prefix": "cooled_"
            }
        }
    ]
}
```

### Step Types

**`configure`** — Set camera parameters before the next step. Values outside the parameter's valid range are auto-clamped to the nearest valid value, with a warning printed to stderr.

```json
{ "configure": { "exposure": 200, "gain": 5.0 } }
```

**`capture`** — Acquire frames. All fields are optional and inherit from `settings`.

```json
{
    "capture": {
        "configure": {
            "exposure": 200,
            "gain": 5.0
        },
        "frames": 10,
        "output": "./subdir",
        "format": "csv",
        "prefix": "scan_"
    }
}
```

(As noted above, a legacy `save_metadata` field here is accepted but ignored.)

### Parameter Scans

Both a standalone `configure` block and the `configure` sub-object inside
`capture` accept arrays. Every array is expanded into a cartesian product of
combinations, and each combination is applied before capturing:

```json
{
    "capture": {
        "configure": {
            "exposure": [100, 200, 300, 400],
            "gain": [1.0, 2.0]
        },
        "frames": 5,
        "output": "./qhy990/dark",
        "prefix": "emva_dark"
    }
}
```

This performs 8 captures (4 exposures × 2 gains). Non-array values are applied
to every combination. Combination order follows parameter-name order; later
names vary fastest. An empty array is rejected when loading the sequence.

For large sweeps, a scalar string of the form `"min:max:step"` is shorthand
for an inclusive numeric range. For example, `"100:1000:100"` expands to
`100, 200, 300, ..., 1000` (10 values):

```json
{
    "capture": {
        "configure": {
            "exposure": "100:1000:100",
            "gain": [1.0, 2.0]
        },
        "frames": 5
    }
}
```

This performs 20 captures (10 exposures × 2 gains). Both endpoints are always
included: when `max - min` is not a multiple of `step`, the final interval is
shorter (for example `"0:10:3"` gives `0, 3, 6, 9, 10`). Fractional values such
as `"0.5:2.0:0.25"` are supported. `step` must be greater than 0 and `min` must
not be greater than `max`; otherwise the sequence is rejected when loading,
naming the offending step and parameter.

Range syntax applies only to a top-level string. Array elements are taken
literally, so to pass a string parameter that itself looks like a range, wrap
it in an array: `["1:2:3"]`.

When arrays appear in a standalone `configure` step, all combinations are
applied in sequence, so only the last combination remains active for the next
step. Use `configure` inside `capture` for parameter sweeps.

**`wait_stable`** — Poll an extrinsic parameter until it stabilizes.

| Field | Default | Description |
|-------|---------|-------------|
| `parameter` | (required) | Parameter name (e.g. `cooling_sensor_temp`) |
| `target` | (required) | Target value |
| `tolerance` | `0.1` | Allowed deviation from target |
| `window_sec` | `10` | Time window over which stability must hold |
| `timeout_sec` | `300` | Maximum wait before aborting |

The parameter is polled every 500ms. Stability is reached when all readings in the time window are within `tolerance` of `target`. Progress is printed continuously so the user can monitor the approach.

### CLI Overrides

When using `--sequence`, CLI arguments for `--output`, `--format`, `--prefix`, and `--suffix` act as fallbacks for any `settings` fields not specified in the JSON.

## Parameter Flags

`--list-params` annotates parameters with flags:

| Flag | Meaning |
|------|---------|
| `[readonly]` | Cannot be modified |
| `[extrinsic]` | Value depends on environment/time; user cannot set it directly |
| `[dynamic]` | Value may change with other parameters or conditions |

Extrinsic parameters (e.g. sensor temperature) are ideal targets for `wait_stable`. Read-only + extrinsic parameters change on their own and should be polled rather than set.

## Build

```bash
.\build_preset.bat debug
```

The CLI binary is at `build/msvc-debug/bin/Debug/ezspeccam.exe`. The Mock plugin is deployed alongside it automatically so `--list` and a `mock-001` camera are usable out of the box.

The CLI is a standalone `ezspeccam` executable built when `EZSPECCAM_BUILD_APP=ON`. It does **not** link Qt Widgets / OpenGL; only Qt::Core and Qt::Gui are used.

## Notes for Migrating from Pre-Merge CLI

- The binary is now `ezspeccam.exe` (was `ezspeccam_cli.exe`).
- CSV output is now the **wide format** (one line per image row, values comma-separated, no header). The previous CLI wrote a long format with `Row,Col,Value` header and one line per pixel; that format is no longer produced.
- The metadata sidecar (`_metadata.json`) now always contains a `softwareSettings` object (empty `{}` in headless mode). The previous CLI schema did not include this key.
