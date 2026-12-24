"""Tell the game of each car of a batch, and refuse a Creature Isle car in a batch that does not say so.

usage: car_game.py <train folder> <batch game> <short:branch>...

A car names its game in its line of queue_all.txt ("game=creature-isle") or in its PR body prs/<short>.md (a line
"Game: creature-isle", or the label form "Game: Creature Isle (CI)."). A car with no game is a car of the base game. The batch game is "" for a batch line with no
"game=", which is a batch of the base game. A batch of Creature Isle can also hold cars of the base game.

Prints one line for the batch and then one for each car: name, game id, label, full name, with tabs between them.
Exit 26: an unknown game, two different games for one car, a branch name that starts with "ci-" and no game, or a
Creature Isle car in a batch of the base game.
"""

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[3]))
import obconfig  # noqa: E402

BAD_GAME = 26


def games_of_car(train, car):
    """Every game that the working files of the train name for a car"""
    named = set()
    queue = train / "queue_all.txt"
    if queue.is_file():
        for line in queue.read_text(encoding="utf-8", errors="replace").splitlines():
            if car in line.split():
                named.update(re.findall(r"\bgame=([^\s;,)]+)", line))
    body = train / "prs" / f"{car.split(':', 1)[0]}.md"
    if body.is_file():
        named.update(re.findall(r"^Game: *(.*?) *$", body.read_text(encoding="utf-8", errors="replace"), re.M))
    return named


def id_of_text(config, text):
    """The game id for the text of a "Game:" line: an id, or the label form "Base game (BW)." that the train writes"""
    text = text.strip()
    if text in config["games"]:
        return text
    form = re.fullmatch(r"(.+?) *\(([^()]+)\)\.?", text)
    if form:
        for name, game in config["games"].items():
            if (game["name"], game["label"]) == (form.group(1), form.group(2)):
                return name
    return obconfig.game_of(config, text.rstrip("."))[0]


def car_game(config, train, car):
    """The id of the game of a car"""
    named = games_of_car(train, car)
    ids = {id_of_text(config, name) for name in named}
    if len(ids) > 1:
        raise ValueError(f"{car} has two games: {', '.join(sorted(ids))}")
    if not ids and car.split(":", 1)[-1].startswith("ci-"):
        raise ValueError(
            f"{car} has the branch name of a Creature Isle lane, but no game: write game=<id> in queue_all.txt"
        )
    return ids.pop() if ids else obconfig.BASE_GAME


def lines_of_batch(config, train, batch_game, cars):
    batch, _ = obconfig.game_of(config, batch_game)
    found = [("batch", batch)]
    for car in cars:
        game = car_game(config, train, car)
        if game != batch and game != obconfig.BASE_GAME:
            raise ValueError(f"{car} is a car of {game}, and the batch does not say game={game}")
        found.append((car, game))
    return [
        "\t".join((name, game, config["games"][game]["label"], config["games"][game]["name"])) for name, game in found
    ]


def main(arguments):
    if len(arguments) < 2:
        sys.exit(__doc__)
    try:
        config, _ = obconfig.load()
        print("\n".join(lines_of_batch(config, Path(arguments[0]), arguments[1], arguments[2:])))
    except ValueError as error:
        print(f"STOP: game: {error}", file=sys.stderr)
        return BAD_GAME
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
