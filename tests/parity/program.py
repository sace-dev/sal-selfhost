"""Program builder: SAL source plus an independently modelled expected result."""
from typing import NamedTuple

TRAPS = ("overflow", "division by zero", "cast out of range", "contract violated",
         "index out of bounds", "assertion failed")
OVERFLOW, DIVIDE, CAST, CONTRACT, BOUNDS, ASSERTION = range(1, 7)

DIGIT = 'stringSlice("0123456789", {0} as Int, ({0} as Int) + 1)'
HELPERS = {
    "numberText": f"""function numberText(value: Int) returns String effects [alloc]
do
  if value > -10 and value < 0
    return "-" + numberText(-value)
  end
  if value < 0
    return numberText(value / 10) + numberText(-(value % 10))
  end
  if value > 9
    return numberText(value / 10) + numberText(value % 10)
  end
  return {DIGIT.format("value")}
end""",
    "unsignedText": f"""function unsignedText(value: UInt128) returns String effects [alloc]
do
  var rest = value
  var digits = ""
  while rest > 9
    let digit = rest % 10
    digits = {DIGIT.format("digit")} + digits
    rest = rest / 10
  end
  return {DIGIT.format("rest")} + digits
end""",
    "signedText": """function signedText(value: Int128) returns String effects [alloc]
do
  if value < 0
    return "-" + unsignedText((-(value + 1)) as UInt128 + 1)
  end
  return unsignedText(value as UInt128)
end""",
}


class Trap(Exception):
    """A modelled runtime fault carrying its SAL trap code."""

    def __init__(self, code):
        super().__init__(TRAPS[code - 1])
        self.code = code


class Case(NamedTuple):
    index: int
    families: tuple
    source: str
    output: str = ""      # exact text returned by `main`
    trap: int = 0         # expected trap code, 0 when `main` returns
    diagnostic: str = ""  # nonempty: `check` must reject with this text


def quote(text):
    for raw, escaped in (("\\", "\\\\"), ('"', '\\"'), ("\n", "\\n"), ("\t", "\\t")):
        text = text.replace(raw, escaped)
    return f'"{text}"'


class Program:
    """Accumulates declarations, `main` statements and the predicted trace."""

    def __init__(self, rng):
        self.rng = rng
        self.declarations = []
        self.body = []
        self.trace = []
        self.trap = 0
        self.serial = 0
        self.helpers = set()

    def fresh(self, stem):
        self.serial += 1
        return f"{stem}{self.serial}"

    def declare(self, *blocks):
        self.declarations.extend(blocks)

    def add(self, *lines):
        self.body.extend(lines)

    def fault(self, code):
        """Record that execution stops here. Only the first fault is observable."""
        self.trap = self.trap or code

    def text(self, expression, value):
        self.add(f'log = log + {expression} + "\\n"')
        self.trace.append(value)

    def number(self, expression, value, helper="numberText"):
        self.helpers.add(helper)
        self.text(f"{helper}({expression})", str(value))

    def flag(self, expression, value):
        self.add(f"if {expression}", '  log = log + "yes\\n"', "else", '  log = log + "no\\n"', "end")
        self.trace.append("yes" if value else "no")

    def source(self):
        wanted = set(self.helpers)
        if "signedText" in wanted:
            wanted.add("unsignedText")
        parts = [HELPERS[name] for name in HELPERS if name in wanted] + self.declarations
        body = "\n".join("  " + line for line in self.body)
        entry = f'function main() returns String effects [alloc]\ndo\n  var log = ""\n{body}\n  return log\nend\n'
        return "\n\n".join([*parts, entry])

    def output(self):
        return "" if self.trap else "".join(line + "\n" for line in self.trace)
