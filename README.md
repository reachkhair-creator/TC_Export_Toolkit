# TC_Export_Toolkit

**PDF + DXF + STEP + JT Exporter for Teamcenter — C ITK**

> Cut manual CAD export time by 85%. One ITK binary. Four formats. Zero NX sessions required.

[![Language](https://img.shields.io/badge/Language-C-blue.svg)]()
[![Platform](https://img.shields.io/badge/Platform-Teamcenter%202312%2F2412-green.svg)]()
[![SDK](https://img.shields.io/badge/SDK-ITK%2013.x-orange.svg)]()
[![License](https://img.shields.io/badge/Use-Educational%20%2B%20TC%20License%20Required-lightgrey.svg)]()

---

## What it does

`TC_Export_Toolkit` is a production-grade ITK C utility that accepts a Teamcenter Dataset UID
and exports it to up to four engineering formats in a single batch run —
from the command line or triggered by a BPM/EPM workflow handler.

| Format | Source Dataset Type | Method |
|--------|--------------------|-----------------------------|
| **PDF** | Drawing, UGMASTER, CGM | `CGM_plot_file` + `tcplot` fallback |
| **DXF** | DWG, DXF | `tcconverter` (TC IX) or direct copy |
| **STEP AP242** | UGMASTER, NX 3D | `nxmanager -batch` STEP translator |
| **JT** | Any 3D / UGMASTER | `vis_trans` or existing JT named ref |

---

## How it works

```
argv[1]=UID   argv[2]="PDF,DXF,STEP,JT"   argv[3]=/output/path
      │                    │                        │
      ▼                    ▼                        ▼
┌─────────────┐   ┌─────────────────┐   ┌──────────────────────┐
│  TC Login   │   │  Parse Format   │   │  Build Output Path   │
│ ITK_auto_   │──▶│  CSV → array   │──▶│  PartNum_Rev_FMT.ext │
│  login()    │   │                 │   │                      │
└─────────────┘   └─────────────────┘   └──────────────────────┘
      │
      ▼
┌──────────────────────────────────────────────────────────────┐
│  AE_ask_dataset_type()  →  route to handler                  │
│                                                              │
│  ┌──────────┐  ┌──────────┐  ┌──────────┐  ┌────────────┐  │
│  │export_pdf│  │export_dxf│  │export_   │  │ export_jt  │  │
│  │CGM_plot  │  │tcconvert │  │step      │  │ vis_trans  │  │
│  │+ tcplot  │  │or cp     │  │nxmanager │  │ or JT copy │  │
│  └────┬─────┘  └────┬─────┘  └────┬─────┘  └─────┬──────┘  │
└───────┼─────────────┼─────────────┼───────────────┼─────────┘
        │             │             │               │
        ▼             ▼             ▼               ▼
  Part_Rev_PDF  Part_Rev_DXF  Part_Rev_STEP  Part_Rev_JT
  .pdf          .dxf          .stp           .jt
                                    │
                                    ▼
                    Summary: "Success: 4/4 | Failed: 0/4"
                    Exit: 0=all ok | 1=partial | 2=all failed
```

**Non-fatal error design:** if one format fails (e.g. STEP on a 2D drawing),
remaining formats continue. BPM handlers use the exit code to route workflows.

---

## Build

### Prerequisites

- Teamcenter 2312 or 2412 with ITK SDK
- TC Visualization Mockup (for `vis_trans` + `CGM_plot_file`)
- TC Integration for AutoCAD (for `tcconverter`, DXF path)
- NX 2306+ with managed process support (for STEP path)
- GCC 9+ or equivalent C99 compiler

### Environment Setup

```bash
source $TC_ROOT/tc_profilevars
export TC_ROOT=/opt/siemens/teamcenter/2412
export UGII_BASE_DIR=/opt/siemens/nx/2406
```

### Compile

```bash
# Using the included Makefile
cd src/
make

# Or manually
gcc -std=c99 -O2 -o TC_Export_Toolkit TC_Export_Toolkit.c \
    -I$TC_ROOT/include \
    -L$TC_ROOT/lib \
    -litk -lae -ltccore -lvis -lcgmplot -lm \
    -Wl,-rpath,$TC_ROOT/lib
```

```bash
# Debug build
make debug

# Install to $TC_ROOT/tcbin
make install

# Clean
make clean
```

---

## Usage

```bash
./TC_Export_Toolkit <DatasetUID> <Formats_CSV> <OutputPath>
```

### Examples

```bash
# Export all 4 formats
./TC_Export_Toolkit AABB1122CCDD "PDF,DXF,STEP,JT" /exports/ECO-2024-042

# PDF only (supplier drawing package)
./TC_Export_Toolkit AABB1122CCDD "PDF" /exports/supplier-pkg

# STEP + JT for DMU review
./TC_Export_Toolkit AABB1122CCDD "STEP,JT" /exports/dmu-review

# PDF + DXF for 2D CAD dataset
./TC_Export_Toolkit AABB1122CCDD "PDF,DXF" /exports/2d-release
```

### Output structure

```
/exports/ECO-2024-042/
├── 1100-0042_B_PDF.pdf    ← Drawing PDF, all sheets
├── 1100-0042_B_DXF.dxf    ← 2D CAD for supplier
├── 1100-0042_B_STEP.stp   ← AP242 with PMI
└── 1100-0042_B_JT.jt      ← Active Workspace viewer
```

### Exit codes

| Code | Meaning |
|------|---------|
| `0` | All requested formats exported successfully |
| `1` | Partial success — check log for failed formats |
| `2` | All formats failed |

---

## BPM / EPM Workflow Integration

Register as a post-action handler on your Release or ECO process:

```c
/* Register in your workflow action handler init */
EPM_add_action_handler(
    "TC_Export_Toolkit_Action",
    export_toolkit_action_handler,
    EPM_after_action
);
```

The toolkit reads `TC_USER`, `TC_PASSWORD`, `TC_SERVER` from environment —
fully compatible with TC Workflow Engine batch credentials.

Sample EPM handler wrapper:

```c
int export_toolkit_action_handler(EPM_action_message_t msg)
{
    /* Extract dataset UID from workflow target */
    tag_t  target = msg.attachments[0];
    char   uid[64];
    ITK_ask_tag_uid(target, uid);

    char cmd[1024];
    snprintf(cmd, sizeof(cmd),
             "$TC_ROOT/tcbin/TC_Export_Toolkit %s PDF,JT /exports/auto",
             uid);
    return system(cmd) == 0 ? ITK_ok : ITK_err;
}
```

---

## Key ITK APIs Used

```c
ITK_auto_login()                    // Batch session init
ITK_string_to_tag()                 // UID → tag_t resolution
AE_ask_dataset_type()               // Identify dataset format class
AE_ask_all_dataset_named_refs()     // Get all file references
AE_ask_dataset_file()               // Resolve OS file path from ref tag
AE_ask_dataset_rev()                // Get owning item revision
AOM_ask_value_string()              // Read item_id / current_id properties
CGM_plot_file()                     // CGM → PDF rendering
ITK_ask_tag_uid()                   // tag_t → UID string
AOM_load() / AOM_unload()           // Object memory management
MEM_alloc() / MEM_free()            // TC memory manager (never use malloc)
TC_write_syslog()                   // TC system log
```

---

## Tech Stack

| Component | Technology |
|-----------|-----------|
| Core language | C (C99) |
| PLM platform | Siemens Teamcenter 2312 / 2412 |
| ITK SDK | TC ITK 13.x |
| 3D export | NX Managed Process (`nxmanager -batch`) |
| JT generation | TC Visualization (`vis_trans`) |
| PDF rendering | `CGM_plot_file` + `tcplot` fallback |
| DXF conversion | TC IX Converter (`tcconverter`) |
| Memory | `MEM_alloc` / `MEM_free` — TC memory manager |
| Logging | `TC_write_syslog` + timestamped stdout |

---

## Project Structure

```
TC_Export_Toolkit/
├── src/
│   ├── TC_Export_Toolkit.c   ← Main source (ITK C)
│   └── Makefile              ← TC SDK build rules
├── docs/
│   └── LinkedIn_Post.txt     ← LinkedIn post (copy-paste ready)
└── README.md                 ← This file
```

---

## Limitations & Notes

- **STEP export** requires NX Managed Process — cannot run pure ITK without NX installed
- **PDF via CGM_plot_file** requires TC Visualization Mockup or Lifecycle Visualization package
- **DXF path** requires TC Integration for AutoCAD (`tcconverter` binary)
- JT fast-path (copy existing named ref) fires automatically when TC Vis Translation has pre-run
- All strings use `MEM_alloc` / `MEM_free` — never mix with standard `malloc` / `free`
- Tested on Linux (RHEL 8 / Ubuntu 22.04); Windows port requires path separator adjustments

---

## Demo

> *[GIF placeholder — screen recording in progress]*
>
> Will show: ECO release trigger → TC_Export_Toolkit batch run →
> 4 files appear in output folder → JT opens in Active Workspace viewer

---

## License & Use

```
FOR EDUCATIONAL USE ONLY.
Requires a valid Siemens Teamcenter license and appropriate SDK agreement.
This code is provided as a reference implementation for ITK development.
Not affiliated with or endorsed by Siemens Digital Industries Software.
```

---

## Author

**Syed** — PLM / Teamcenter Solution Architect | 20 years | Sharjah, UAE

Specializations: Teamcenter 2412 · BMIDE · ITK/SOA · Active Workspace · NX · PLM-ERP Integration · GCC Manufacturing

---

## Topics

`teamcenter` · `itk` · `cad-export` · `step-ap242` · `jt-format` · `pdf-generation` · `dxf` · `plm-automation` · `nx` · `siemens` · `active-workspace` · `epm-workflow` · `c-programming` · `gcc` · `uae` · `manufacturing`
