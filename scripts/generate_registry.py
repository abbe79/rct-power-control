#!/usr/bin/env python3
"""Generates C++ RctRegistryData.h from python-rctclient's official 895-OID registry and fault docs.

Usage:
  python3 scripts/generate_registry.py --rctclient-dir ./python-rctclient
  RCTCLIENT_DIR=./python-rctclient python3 scripts/generate_registry.py
"""

import argparse
import os
from pathlib import Path
import re
import sys

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUT = REPO_ROOT / "src" / "rct" / "RctRegistryData.h"


def cpp_escape(s: str | None) -> str:
    if not s:
        return ""
    return (
        s.replace("\\", "\\\\")
        .replace('"', '\\"')
        .replace("\n", " ")
        .replace("\r", "")
    )


def map_dt(dt, data_type_cls) -> str:
    mapping = {
        data_type_cls.UNKNOWN: "RctDataType::Unknown",
        data_type_cls.BOOL: "RctDataType::Bool",
        data_type_cls.UINT8: "RctDataType::UInt8",
        data_type_cls.INT8: "RctDataType::Int8",
        data_type_cls.UINT16: "RctDataType::UInt16",
        data_type_cls.INT16: "RctDataType::Int16",
        data_type_cls.UINT32: "RctDataType::UInt32",
        data_type_cls.INT32: "RctDataType::Int32",
        data_type_cls.ENUM: "RctDataType::Enum",
        data_type_cls.FLOAT: "RctDataType::Float",
        data_type_cls.STRING: "RctDataType::String",
        data_type_cls.TIMESERIES: "RctDataType::Timeseries",
        data_type_cls.EVENT_TABLE: "RctDataType::EventTable",
        data_type_cls.BATTERY_MODULE_STATUS: "RctDataType::BatteryModuleStatus",
        data_type_cls.BATTERY_MODULE_STATISTICS: "RctDataType::BatteryModuleStatistics",
        data_type_cls.BATTERY_MODULE_RESISTANCE: "RctDataType::BatteryModuleResistance",
    }
    return mapping.get(dt, "RctDataType::Unknown")


def load_faults(faults_rst: Path) -> list[tuple[int, str]]:
    if not faults_rst.is_file():
        print(f"Warning: fault documentation not found at {faults_rst}; skipping fault descriptions.", file=sys.stderr)
        return []
    faults = []
    with faults_rst.open("r", encoding="utf-8") as fh:
        for line in fh:
            m = re.match(r"^(\d+)\s+(.+)$", line.strip())
            if m:
                desc = m.group(2).strip().replace("``", "")
                faults.append((int(m.group(1)), desc))
    return faults


def parse_args() -> argparse.Namespace:
    default_rct_dir = os.environ.get("RCTCLIENT_DIR", str(REPO_ROOT / "python-rctclient"))
    parser = argparse.ArgumentParser(
        description="Generate C++ RctRegistryData.h from python-rctclient."
    )
    parser.add_argument(
        "--rctclient-dir",
        type=Path,
        default=Path(default_rct_dir),
        help="Path to python-rctclient checkout (default: $RCTCLIENT_DIR or ./python-rctclient).",
    )
    parser.add_argument(
        "--faults-rst",
        type=Path,
        default=None,
        help="Optional path to inverter_faults.rst (default: <rctclient-dir>/docs/inverter_faults.rst).",
    )
    parser.add_argument(
        "--out",
        type=Path,
        default=DEFAULT_OUT,
        help="Output header path (default: src/rct/RctRegistryData.h).",
    )
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    rct_src = args.rctclient_dir / "src"
    if rct_src.is_dir():
        sys.path.insert(0, str(rct_src))

    try:
        from rctclient.registry import REGISTRY
        from rctclient.types import DataType
    except ImportError as exc:
        print(
            f"Error: could not import rctclient ({exc}). "
            "Pass --rctclient-dir <path-to-python-rctclient> or install rctclient.",
            file=sys.stderr,
        )
        sys.exit(1)

    faults_rst = args.faults_rst or (args.rctclient_dir / "docs" / "inverter_faults.rst")
    out_path = args.out
    out_path.parent.mkdir(parents=True, exist_ok=True)

    all_objs = sorted(REGISTRY.all(), key=lambda o: (o.group.name, o.name))
    faults = load_faults(faults_rst)

    lines = [
        "#pragma once",
        "// Auto-generated from python-rctclient official registry (895 OIDs + 130 fault descriptions).",
        '#include "RctTypes.h"',
        "#include <QHash>",
        "#include <QMap>",
        "#include <QVector>",
        "",
        "namespace rct {",
        "",
        "inline const QVector<RctOidInfo>& allOids() {",
        "    static const QVector<RctOidInfo> kOids = {",
    ]

    for o in all_objs:
        enum_entries = []
        if o.enum_map:
            for k, v in sorted(o.enum_map.items()):
                enum_entries.append(f'{{{int(k)}, QStringLiteral("{cpp_escape(str(v))}")}}')
        enum_init = "{" + ", ".join(enum_entries) + "}"
        lines.append(
            f'        RctOidInfo{{0x{o.object_id:08X}u, QStringLiteral("{cpp_escape(o.name)}"), '
            f'QStringLiteral("{cpp_escape(o.group.name)}"), {map_dt(o.request_data_type, DataType)}, '
            f'{map_dt(o.response_data_type, DataType)}, QStringLiteral("{cpp_escape(o.unit)}"), '
            f'QStringLiteral("{cpp_escape(o.description)}"), {enum_init}}},'
        )

    lines += [
        "    };",
        "    return kOids;",
        "}",
        "",
        "inline const RctOidInfo* findOidById(quint32 id) {",
        "    static const QHash<quint32, const RctOidInfo*> kById = [] {",
        "        QHash<quint32, const RctOidInfo*> m;",
        "        for (const auto& item : allOids()) m.insert(item.id, &item);",
        "        return m;",
        "    }();",
        "    return kById.value(id, nullptr);",
        "}",
        "",
        "inline const RctOidInfo* findOidByName(const QString& name) {",
        "    static const QHash<QString, const RctOidInfo*> kByName = [] {",
        "        QHash<QString, const RctOidInfo*> m;",
        "        for (const auto& item : allOids()) m.insert(item.name, &item);",
        "        return m;",
        "    }();",
        "    return kByName.value(name, nullptr);",
        "}",
        "",
        "inline const QMap<int, QString>& faultDescriptions() {",
        "    static const QMap<int, QString> kFaults = {",
    ]

    for bit, desc in faults:
        lines.append(f'        {{{bit}, QStringLiteral("{cpp_escape(desc)}")}},')

    lines += [
        "    };",
        "    return kFaults;",
        "}",
        "",
        "} // namespace rct",
        "",
    ]

    with out_path.open("w", encoding="utf-8") as fh:
        fh.write("\n".join(lines))
    print(f"Generated {out_path} ({len(all_objs)} OIDs, {len(faults)} fault bits)")


if __name__ == "__main__":
    main()
