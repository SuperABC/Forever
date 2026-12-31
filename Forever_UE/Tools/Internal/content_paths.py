"""Shared ownership lookup for the editor asset-generation scripts.

Content/Asset is split into Core (also used by the main game / other mods) and
Basic (only the built-in Basic mod). Keep this list in sync when moving assets.
"""
import json
import os

with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "content_ownership.json"), encoding="utf-8") as _f:
    CORE_RELATIVE_PATHS = frozenset(json.load(_f))


def asset_path(relative_path):
    """Return the /Game/Asset path for a path relative to Content/Asset."""
    side = "Core" if relative_path in CORE_RELATIVE_PATHS else "Basic"
    return "/Game/Asset/%s/%s" % (side, relative_path)
