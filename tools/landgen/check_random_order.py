#!/usr/bin/env python3
# Copyright (c) 2018-2026 openblack developers
#
# Checks that the land generator never takes two random numbers in one expression.
#
# C++ does not fix the order in which the operands of an operator or the arguments of a call are computed. MSVC, GCC
# and Emscripten pick different orders, so two random draws in one expression give a different land on each platform.
# The tool reads each source of components/landgen and prints each statement that has two or more draws. A draw is a
# call of a Next function of the generator, a pass of the generator to another function, or a call of a function of
# the same file that takes the generator. Exit code 0 means no finding, 1 means a finding.
import glob
import os
import re
import sys


def _strip_comments(text):
    return re.sub(r'//[^\n]*', '', re.sub(r'/\*.*?\*/', lambda m: '\n' * m.group(0).count('\n'), text, flags=re.S))


_KEYWORDS = {'struct', 'class', 'namespace', 'else', 'do', 'enum', 'const', 'noexcept', 'mutable', 'try', 'union'}


def _StartsBracedList(text, position):
    """True when the brace just before position opens a braced initialiser, whose elements C++ computes in order."""
    if position == 0 or text[position - 1] != '{':
        return False
    before = text[: position - 1].rstrip()
    if not before:
        return False
    if before[-1] in '=,(':
        return True
    word = re.search(r'(\w+)$', before)
    if word:
        return word.group(1) not in _KEYWORDS and not re.search(r'\b(?:struct|class|namespace|enum)\s+\w+$', before)
    return before[-1] == '>'


def _SplitAtTopLevelCommas(statement):
    pieces, depth, start = [], 0, 0
    for index, character in enumerate(statement):
        if character in '([':
            depth += 1
        elif character in ')]':
            depth -= 1
        elif character == ',' and depth == 0:
            pieces.append(statement[start:index])
            start = index + 1
    pieces.append(statement[start:])
    return pieces


def _SplitAtTopLevelConditional(statement):
    pieces, depth, start = [], 0, 0
    for index, character in enumerate(statement):
        if character in '([':
            depth += 1
        elif character in ')]':
            depth -= 1
        elif depth == 0 and (
            character == '?'
            or (character == ':' and statement[index - 1 : index] != ':' and statement[index + 1 : index + 2] != ':')
        ):
            pieces.append(statement[start:index])
            start = index + 1
    pieces.append(statement[start:])
    return pieces


def _CountDraws(consumer, statement, nameSet):
    """Count the draws of a statement. A pass of the generator to a function that the file names is part of that call."""
    count = 0
    for match in consumer.finditer(statement):
        if match.group(0)[0] in '(,':
            depth, index = 0, match.start()
            if match.group(0)[0] == ',':
                while index > 0:
                    index -= 1
                    if statement[index] == ')':
                        depth += 1
                    elif statement[index] == '(':
                        if depth == 0:
                            break
                        depth -= 1
            name = re.search(r'(\w+)\s*$', statement[:index])
            if name and name.group(1) in nameSet:
                continue
        count += 1
    return count


def FindUnorderedDraws(text):
    """Return a list of (line, draw count, statement) for each statement with two or more random draws."""
    text = _strip_comments(text)
    lambdas = set()
    for m in re.finditer(r'(?:const\s+)?auto\s+(\w+)\s*=\s*\[[^\]]*\]', text):
        body = text[m.end() : m.end() + 3000]
        end = body.find('};')
        if end >= 0 and re.search(r'\brandom\b|\brng\b', body[:end]):
            lambdas.add(m.group(1))
    functions = set(re.findall(r'(\w+)\s*\([^;{)]*Random\s*&', text))
    names = sorted(lambdas | functions)
    nameSet = set(names)
    draw = r'\b(?:random|rng)\s*\.\s*Next\w*\s*\('
    if names:
        draw += r'|\b(?:' + '|'.join(names) + r')\s*\('
    passed = r'[(,]\s*(?:random|rng)\s*(?=[,)])'
    consumer = re.compile(draw + '|' + passed)
    findings = []
    position = 0
    for m in re.finditer(r'[;{}]', text):
        statement = text[position : m.start()]
        pieces = [statement]
        if _StartsBracedList(text, position):
            pieces = _SplitAtTopLevelCommas(statement)
        # The condition of a conditional operator is a sequence point and only one branch runs.
        pieces = [part for piece in pieces for part in _SplitAtTopLevelConditional(piece)]
        for piece in pieces:
            count = _CountDraws(consumer, piece, nameSet)
            if count >= 2:
                line = text.count(chr(10), 0, position + len(statement) - len(statement.lstrip())) + 1
                findings.append((line, count, ' '.join(piece.split())[:300]))
        position = m.end()
    return findings


def SourcesOf(root):
    return sorted(
        glob.glob(os.path.join(root, 'src', '*.cpp')) + glob.glob(os.path.join(root, 'include', 'landgen', '*.h'))
    )


def main(argv):
    root = argv[1] if len(argv) > 1 else os.path.join(os.path.dirname(__file__), '..', '..', 'components', 'landgen')
    sources = SourcesOf(root)
    if not sources:
        print(f'No land generator source found in {root}')
        return 1
    failed = False
    for source in sources:
        with open(source, encoding='utf-8') as handle:
            for line, count, statement in FindUnorderedDraws(handle.read()):
                failed = True
                print(f'{os.path.basename(source)}:{line}: {count} random draws in one expression: {statement}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
