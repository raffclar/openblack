"""The domains of the progress folder that are not of the base game.

The base game has no mark: each folder of the progress folder is a domain of the base game, except the folders here.
Such a domain has a score of its own. It never counts in the total of the base game.

The folders of such a domain mirror the folders of the base game (creature_isle/creature/leash.md), and work with no
base counterpart has a folder of its own (creature_isle/trials/). The index gives each of these folders a part.
"""

OTHER_GAMES = {"creature_isle": "Creature Isle (CI)"}


def base_domains(domains):
    """The domains of the base game, in the same order"""
    return {name: value for name, value in domains.items() if name not in OTHER_GAMES}


def other_domains(domains):
    """The domains of the other games, in the same order"""
    return {name: value for name, value in domains.items() if name in OTHER_GAMES}


def folder_parts(files):
    """The files of a domain of another game by their first folder, in order: the files with no folder come first"""
    parts = {}
    for entry in sorted(files, key=lambda e: ("/" in e[0], e[0])):
        folder = entry[0].split("/")[0] if "/" in entry[0] else ""
        parts.setdefault(folder, []).append(entry)
    return parts
