"""Check that keys in ESPHome YAML follow a set order.

Keys must follow the order of the lists below.
Unlisted keys may only sit between groups, or at an end, "on_*" matches any trigger.
Where possible, we follow the ESPHome docs examples, with a few "house rules" where the docs are split or thin.

Usage: check_key_order.py [FILE ...]  (default: every YAML file in git)
"""

import os
import sys
from bisect import bisect
from collections.abc import Iterator
from dataclasses import dataclass
from pathlib import Path

import pygit2
import yaml
from yaml.nodes import MappingNode, Node, SequenceNode

TOP_LEVEL_ORDER = [
    ["substitutions"],
    ["esphome", "esp32", "esp8266"],
    ["wifi"],
    ["logger"],
    ["api"],
    ["ota"],
]

KEY_ORDER = [
    [
        "platform",
        "id",
        "name",
        "pin",
        "sensor",
        "power_id",
        "lambda",
        "condition",
    ],
    [
        "icon",
        "internal",
        "disabled_by_default",
        "entity_category",
        "device_id",
        "web_server",
        "setup_priority",
    ],
    [
        "unit_of_measurement",
        "device_class",
        "state_class",
        "accuracy_decimals",
        "force_update",
        "expire_after",
    ],
    ["update_interval"],
    ["then", "else", "filters", "on_*"],
]


@dataclass(frozen=True)
class Violation:
    """A key that can't sit where it is: between the listed keys after and before (None at either end)."""

    path: Path
    line: int
    column: int
    key: str
    after: str | None
    before: str | None

    @property
    def message(self) -> str:
        if self.after is None:
            return f"{self.key} can't come before {self.before}"
        if self.before is None:
            return f"{self.key} can't come after {self.after}"
        return f"{self.key} can't go between {self.after} and {self.before}"

    def __str__(self) -> str:
        """Modelled after `yamllint`'s parsable format."""
        return (
            f"{self.path}:{self.line}:{self.column}: [error] {self.message} (key-order)"
        )

    def github(self) -> str:
        """A GitHub Actions annotation; the log shows its message, so that is the full parsable line."""
        return f"::error file={self.path.as_posix()},line={self.line},col={self.column},title=key-order::{self}"


def mappings(node: Node) -> Iterator[MappingNode]:
    """Yield every mapping in the tree, outermost first."""
    if isinstance(node, MappingNode):
        yield node
        for _, value in node.value:
            yield from mappings(value)
    elif isinstance(node, SequenceNode):
        for item in node.value:
            yield from mappings(item)


def check(node: MappingNode, order: list[list[str]], path: Path) -> Iterator[Violation]:
    """Yield the violations of one mapping against an order."""
    rank = {key: (g, i) for g, group in enumerate(order) for i, key in enumerate(group)}
    keys = [k for k, _ in node.value if isinstance(k.value, str)]
    # position -> rank, for listed keys only
    listed: dict[int, tuple[int, int]] = {}
    for i, k in enumerate(keys):
        name = k.value
        if name.startswith("on_") and name not in rank:
            name = "on_*"
        if name in rank:
            listed[i] = rank[name]

    # Keep the longest run of listed keys already in order, so each violation is one key to move.
    # position -> longest in-order run of positions ending there
    runs: dict[int, list[int]] = {}
    for i, r in listed.items():
        runs[i] = max(
            (run for j, run in runs.items() if listed[j] <= r), key=len, default=[]
        ) + [i]
    kept = max(runs.values(), key=len, default=[])
    names: dict[int | None, str] = {i: keys[i].value for i in kept}

    for i, k in enumerate(keys):
        if i in kept:
            continue
        pos = bisect(kept, i)
        after = kept[pos - 1] if pos else None
        before = kept[pos] if pos < len(kept) else None
        low = 0 if after is None else listed[after][0]
        # Past the last listed key, any unlisted key may follow.
        high = len(order) if before is None else listed[before][0]
        if i not in listed and low < high:
            continue
        yield Violation(
            path,
            k.start_mark.line + 1,
            k.start_mark.column + 1,
            k.value,
            after=names.get(after),
            before=names.get(before),
        )


def check_file(path: Path) -> Iterator[Violation]:
    """Yield the violations in one YAML file."""
    # compose_all builds the node tree without constructing values, so
    # ESPHome tags such as !secret, !lambda and !include need no handling.
    text = path.read_text(encoding="utf-8")
    for root in yaml.compose_all(text, Loader=yaml.SafeLoader):
        if not isinstance(root, MappingNode):
            continue
        yield from check(root, TOP_LEVEL_ORDER, path)
        for _, value in root.value:
            for node in mappings(value):
                yield from check(node, KEY_ORDER, path)


def main() -> int:
    files = [Path(a) for a in sys.argv[1:]]
    if not files:
        repo = pygit2.Repository(pygit2.discover_repository("."))
        files = [
            Path(os.path.relpath(Path(repo.workdir, entry.path)))
            for entry in repo.index
            if entry.path.endswith((".yaml", ".yml"))
        ]

    output_gha = os.environ.get("GITHUB_ACTIONS") == "true"
    failed = False
    for path in files:
        for v in check_file(path):
            if output_gha:
                print(v.github())
            else:
                print(v)
            failed = True

    return int(failed)


if __name__ == "__main__":
    sys.exit(main())
