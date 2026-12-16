"""The domains of the progress folder that are not of the base game.

The base game has no mark: each folder of the progress folder is a domain of the base game, except the folders here.
Such a domain has a score of its own. It never counts in the total of the base game.
"""

OTHER_GAMES = {"creature_isle": "Creature Isle (CI)"}


def base_domains(domains):
    """The domains of the base game, in the same order"""
    return {name: value for name, value in domains.items() if name not in OTHER_GAMES}


def other_domains(domains):
    """The domains of the other games, in the same order"""
    return {name: value for name, value in domains.items() if name in OTHER_GAMES}
