#!/usr/bin/env python3
"""The GIF and the name of one sprite, fetched from their repositories at fixed
commits and written as the Kconfig fragment a build embeds them from: for a
build on GitHub Actions (.github/workflows/prospector-sprite.yml) and for a
local one (README, "Pokémon sprites").

  sprite_fetch.py --number <n> --out <dir> (--lang ja|en | --name <text>)
                  [--sprites-repo <owner/repo>] [--sprites-ref <sha>] [--sprites-dir <path>]
                  [--names-repo <owner/repo>] [--names-ref <sha>] [--names-path <path>]

Writes into <dir>: sprite.gif, the file <sprites-dir>/<n>.gif of the sprites
repository at its commit (the front view only: a build embeds one GIF, so
back/ is not fetched); names.csv, PokeAPI's pokemon_species_names.csv of the
names repository at its commit, unless --name is given; and sprite.conf, the
fragment with CONFIG_BEACON_SPRITE_GIF (the GIF's absolute path, as
CMakeLists.txt demands) and CONFIG_BEACON_SPRITE_NAME. Each is written as
<file>.part and moved into place only once everything is fetched and the name
is known, the fragment removed first and moved last. So a run that fails
before the moves leaves an earlier run's files as they were, and one that
fails during them leaves no fragment beside another number's GIF.

The name is --name when given: 15 bytes of UTF-8 at most, all printable ASCII
or all katakana (sprite_pack.check_name), without a double quote, a backslash
or "??" (kconfig_takes), else exit 2. Without --name it is
name_dictionary.py's for the number and --lang, which has no default here (the
Actions route's is the workflow's `lang` input, en), else the number itself,
as the sender names a sprite with no name: a species row the CSV lacks, or a
name outside the bar's alphabets after the fold, never stops the build.

Each file comes from raw.githubusercontent.com/<repo>/<sha>/<path> (RAW_BASE),
one request, no clone; a redirect is refused, so the token goes to that URL
alone. A ref is a full commit SHA, exit 2 otherwise: the raw host also
resolves a branch, a tag, a short SHA and main~1, and none of them pins the
file. The defaults are PokeAPI's two repositories at the commits this module
was tried with (DEFAULTS); another repository (a mirror, a fork, a private
copy) needs its ref given too, since the default commit means nothing there:
exit 2 without it. The environment's SPRITES_TOKEN (the workflow's secret
sprites_token), when set, goes as a bearer token with both requests (a private
repository; the caller's GITHUB_TOKEN does not reach another repository).

Exit 0; 1 when a file cannot be fetched (an HTTP error, a redirect included,
the network, a body that is no GIF) or the CSV is not the one expected; 2 for
bad usage or an --out it cannot write. The messages name the number, the
repositories and the refs, which the run's inputs show anyway, never the --out
path nor the name: its alphabet only (sprite_pack.name_kind), as every tool
here. Standard library only, Python 3.9 (macOS's /usr/bin/python3 and the ZMK
build image both run it).
"""
import argparse
import http.client
import os
import re
import sys
import urllib.error
import urllib.parse
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import name_dictionary  # noqa: E402
import sprite_pack  # noqa: E402

RAW_BASE = "https://raw.githubusercontent.com"
TOKEN_ENV = "SPRITES_TOKEN"
DEFAULTS = {
    "sprites_repo": "PokeAPI/sprites",
    "sprites_ref": "1b3b7c0a538dd2226ae08d0d2f8955125075bbd4",  # 2026-11-03
    "sprites_dir": "sprites/pokemon/versions/generation-v/black-white/animated",
    "names_repo": "PokeAPI/pokeapi",
    "names_ref": "6ea97b5641faa12e090866e8144ae8f57764fc64",  # 2026-11-05
    "names_path": "data/v2/csv/pokemon_species_names.csv",
}
REPO_RE = re.compile(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+")
SHA_RE = re.compile(r"[0-9a-f]{40}")
TOKEN_RE = re.compile(r"[!-~]+")
TIMEOUT_S = 60


class Usage(ValueError):
    """Exit 2."""


class FetchError(RuntimeError):
    """Exit 1."""


class NoRedirect(urllib.request.HTTPRedirectHandler):
    """Refuses every redirect, so that urllib raises the HTTPError of its 3xx
    code: a followed one would carry the Authorization header to whatever host
    its Location names."""

    def redirect_request(self, req, fp, code, msg, headers, newurl):
        return None


OPENER = urllib.request.build_opener(NoRedirect)


def kconfig_takes(name):
    """Whether the fragment can carry the name: no double quote or backslash
    (Kconfig escaping) and no "??" (a C trigraph in autoconf.h), as build.sh
    refuses them for --sprite-name."""
    return '"' not in name and "\\" not in name and "??" not in name


def resolve(args, what):
    """(repo, ref) for "sprites" or "names": the defaults, or the given
    repository with its given ref; Usage for another repository without one."""
    repo = getattr(args, what + "_repo") or DEFAULTS[what + "_repo"]
    ref = getattr(args, what + "_ref")
    if not REPO_RE.fullmatch(repo):
        raise Usage("--%s-repo must be owner/repo" % what)
    if not ref:
        if repo != DEFAULTS[what + "_repo"]:
            raise Usage("--%s-repo names another repository: give --%s-ref too, a full commit SHA "
                        "of it (the default ref is a commit of %s)" % (what, what, DEFAULTS[what + "_repo"]))
        ref = DEFAULTS[what + "_ref"]
    if not SHA_RE.fullmatch(ref):
        raise Usage("--%s-ref must be a full commit SHA, 40 lowercase hex digits: "
                    "a branch, a tag or a short SHA would not pin the file" % what)
    return repo, ref


def read_token():
    """SPRITES_TOKEN, or None when it is unset or empty; Usage when it cannot go
    into a header, whose own error would print it."""
    token = os.environ.get(TOKEN_ENV)
    if token and not TOKEN_RE.fullmatch(token):
        raise Usage("%s holds a space, a line break or a character outside ASCII" % TOKEN_ENV)
    return token or None


def raw_url(repo, ref, path):
    return "%s/%s/%s/%s" % (RAW_BASE, repo, ref, urllib.parse.quote(path.strip("/"), safe="/"))


def fetch(url, token):
    """The body at url, FetchError otherwise (its text names the URL and the
    reason, never the body)."""
    headers = {"User-Agent": "zmk-vfx-beacon sprite_fetch"}
    if token:
        headers["Authorization"] = "Bearer " + token
    try:
        with OPENER.open(urllib.request.Request(url, headers=headers), timeout=TIMEOUT_S) as response:
            return response.read()
    except urllib.error.HTTPError as e:
        raise FetchError("%s: HTTP %d" % (url, e.code))
    except urllib.error.URLError as e:
        raise FetchError("%s: %s" % (url, e.reason))
    except OSError as e:
        raise FetchError("%s: %s" % (url, e))
    except http.client.HTTPException as e:
        # The class alone: a BadStatusLine's text is what the server sent.
        raise FetchError("%s: %s" % (url, type(e).__name__))


def check_given_name(name):
    """--name, when the HP bar shows it and Kconfig takes it; Usage otherwise."""
    try:
        sprite_pack.check_name(name)
    except sprite_pack.PackError as e:
        raise Usage("--name: %s" % e)
    if not kconfig_takes(name):
        raise Usage('--name: no double quote, backslash or "??"')
    return name


def dictionary_name(csv_path, number, lang, source):
    """The dictionary's name for the number and language, else the number.
    source names the CSV's repository and commit in a FetchError."""
    try:
        species = name_dictionary.read_names(csv_path).get(number, {})
    except name_dictionary.DictionaryError as e:
        raise FetchError("%s: %s" % (source, e))
    name = name_dictionary.sprite_name(species, lang)
    if name is None or not kconfig_takes(name):
        return str(number)
    return name


class Staged:
    """The files of one run in out_dir, each written as <file>.part (write) and
    moved over an earlier run's together (commit). A refused write is Usage,
    naming the file and never the path."""

    def __init__(self, out_dir):
        self.out_dir = out_dir
        self.names = []

    def path(self, name):
        return os.path.join(self.out_dir, name)

    def write(self, name, data):
        """Writes data as <name>.part and returns that path."""
        part = self.path(name + ".part")
        self.names.append(name)
        try:
            with open(part, "wb") as f:
                f.write(data)
        except OSError as e:
            raise self.refused(name, e)
        return part

    def commit(self, last):
        """Moves every file into place; last is removed first and moved last."""
        name = last
        try:
            if os.path.lexists(self.path(last)):
                os.remove(self.path(last))
            for name in sorted(self.names, key=lambda n: n == last):
                os.replace(self.path(name + ".part"), self.path(name))
        except OSError as e:
            raise self.refused(name, e)

    def discard(self):
        """Removes the .part files a failure left."""
        for name in self.names:
            try:
                os.remove(self.path(name + ".part"))
            except OSError:
                pass

    @staticmethod
    def refused(name, e):
        return Usage("--out: cannot write %s: %s" % (name, e.strerror or "error"))


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="the GIF and the name of one sprite, for a build on GitHub Actions or a local one")
    parser.add_argument("--number", required=True, help="the sprite's number: <number>.gif, and the species row")
    parser.add_argument("--out", required=True, help="the directory for sprite.gif, names.csv and sprite.conf")
    parser.add_argument("--lang", choices=sorted(name_dictionary.LANGUAGES),
                        help="the name's language, required without --name: en, the English name, or ja, the katakana "
                             "name when the HP bar shows it, else the English one")
    parser.add_argument("--name", default="",
                        help="the name itself, in place of the dictionary's: 15 bytes of UTF-8 at most, all printable "
                             "ASCII or all katakana, without a double quote, a backslash or \"??\"")
    for what in ("sprites", "names"):
        parser.add_argument("--%s-repo" % what, default="", help="owner/repo (default %s)" % DEFAULTS[what + "_repo"])
        parser.add_argument("--%s-ref" % what, default="",
                            help="a full commit SHA of it (default %s with the default repository; required with another)"
                                 % DEFAULTS[what + "_ref"])
    parser.add_argument("--sprites-dir", default="", help="the GIFs' directory (default %s)" % DEFAULTS["sprites_dir"])
    parser.add_argument("--names-path", default="", help="the species names CSV (default %s)" % DEFAULTS["names_path"])
    args = parser.parse_args(argv)
    staged = None
    try:
        if not re.fullmatch(r"[1-9][0-9]*", args.number.strip()):
            raise Usage("--number must be a positive integer")
        number = int(args.number)
        if args.name:
            check_given_name(args.name)
        elif args.lang is None:
            raise Usage("give --lang ja or --lang en, or the name itself with --name")
        # Every usage error but a refused write comes before the first request.
        repo, ref = resolve(args, "sprites")
        names_repo, names_ref = (None, None) if args.name else resolve(args, "names")
        token = read_token()
        out_dir = os.path.abspath(args.out)
        try:
            os.makedirs(out_dir, exist_ok=True)
        except OSError as e:
            raise Usage("--out is no directory this can write: %s" % (e.strerror or "error"))
        gif_url = raw_url(repo, ref, "%s/%d.gif" % ((args.sprites_dir or DEFAULTS["sprites_dir"]).strip("/"), number))
        gif = fetch(gif_url, token)
        if gif[:6] not in (b"GIF87a", b"GIF89a"):
            raise FetchError("%s: not a GIF" % gif_url)
        staged = Staged(out_dir)
        name = args.name
        if not name:
            names_csv = fetch(raw_url(names_repo, names_ref, args.names_path or DEFAULTS["names_path"]), token)
            name = dictionary_name(staged.write("names.csv", names_csv), number, args.lang,
                                   "%s@%s" % (names_repo, names_ref[:12]))
        staged.write("sprite.gif", gif)
        staged.write("sprite.conf", ('CONFIG_BEACON_SPRITE_GIF="%s"\nCONFIG_BEACON_SPRITE_NAME="%s"\n'
                                     % (staged.path("sprite.gif"), name)).encode("utf-8"))
        staged.commit(last="sprite.conf")
    except Usage as e:
        print("sprite_fetch: %s" % e, file=sys.stderr)
        return 2
    except FetchError as e:
        print("sprite_fetch: %s" % e, file=sys.stderr)
        return 1
    finally:
        if staged:
            staged.discard()
    print("sprite_fetch: a %d byte GIF, %s, from %s@%s" % (len(gif), sprite_pack.name_kind(name), repo, ref[:12]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
