import texts
from texts import word


def slots(rom):

    def table(base, count):
        tables = [word(rom, base + 4 * lang) for lang in range(5)]
        return [[t + 4 * i for t in tables] for i in range(count)]
    found = texts.runs(rom)
    tables = [word(rom, texts.TABLE + 4 * lang) for lang in range(5)]
    arrays = sorted(a for a, n in found.items() if n == 25)
    ordered = [min(a for a in arrays if a > t) for t in tables]
    blocks = texts.dialogues(rom, found)
    keys = sorted(blocks, key=lambda k: blocks[k][0])
    return {
        'strings.csv': (1, table(texts.TABLE, texts.COUNT)),
        'credits.csv': (1, table(texts.CREDITS, texts.CREDIT_LINES)),
        'quests.csv': (1, [[a + 4 * i for a in ordered] for i in range(25)]),

        'dialogues.csv': (len(texts.DIALOGUE_KEYS), [[[b + 4 * lang for b in blocks[k]] for lang in range(5)] for k in keys]),
    }
