#!/usr/bin/env python3
"""Writes the C++ header of a script package, <Package>Classes.h, from its scripts.

    tools/script_header.py                write the headers of Engine and GUI anew
    tools/script_header.py --check        only tell whether the headers fit the scripts
    tools/script_header.py --print IpDrv  show what the header of another package would be

The scripts decide which native classes there are, which members they have in which order, and which functions
native code has to offer. What is written by hand stays: in the header everything between the line DECLARE_CLASS and
the end of a class, and everything before the first AUTOGENERATE_NAME. An event or delegate gets a function in C++ if
the native code calls it.

A class that is declared noexport has its members in another header, those are not checked here. The same goes for
classes that another header of the package declares: EngineClasses.h includes MaterialClasses.h at their place.

The scripts of the game are not part of this repository, AVARIS_SCRIPTS names the directory with their packages.

Only the headers of Engine and GUI are written by this script. Those of other packages have more parts by hand.
"""
import argparse
import os
import re
import sys
import textwrap
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "src"
ORIGINAL = ROOT / "Original"
# The headers that this script writes, and where the C++ is that calls their events.
WRITTEN = {"Engine": "**/*", "GUI": "**/GUI/*/*"}
# Classes without "native" in their script that the compiled package calls native nevertheless.
KNOWN = {"Engine": {"console", "savedmove"}}
SCRIPTS = Path(os.environ.get("AVARIS_SCRIPTS", ROOT.parent / "Avaris-UC2004"))
WIDTH = 108

PLAIN_TYPES = {"int": "INT", "float": "FLOAT", "bool": "BITFIELD", "byte": "BYTE", "name": "FName", "pointer": "void*", "delegate": "FScriptDelegate"}
MODIFIERS = {
    "var", "const", "editconst", "transient", "private", "protected", "public", "native", "config", "globalconfig",
    "localized", "travel", "input", "export", "editinline", "editinlineuse", "editinlinenotify", "noexport", "cache",
    "automated", "deprecated", "edfindable", "nontrans", "init", "instanced", "optional", "coerce", "out", "skip",
    "final", "static", "simulated", "singular", "latent", "iterator", "exec", "event", "function", "delegate",
    "preoperator", "postoperator", "operator", "editconstarray", "norepnotify", "precache", "simulate", "debugonly", "duplicatetransient",
}
FUNCTIONS = {"event", "function", "delegate", "operator", "preoperator", "postoperator"}
OPERATORS = {"+": "Add", "-": "Subtract", "*": "Multiply", "/": "Divide"}
TOKEN = re.compile(r'"(?:\\.|[^"\\\n])*"|\'[^\'\n]*\'|[A-Za-z_]\w*|\d[\w.]*|::|[^\s\w]')


def preprocess(text):
    """Leaves out what the scripts of a normal build leave out, and the calls of macros."""
    text = re.sub(r"//[^\n]*|/\*.*?\*/", lambda match: "\n" * match.group().count("\n"), text, flags=re.S)
    output, used = [], [True]
    for line in text.split("\n"):
        condition = re.match(r"\s*`if\(`(not|is)defined\((\w+)\)\)", line, re.I)
        if condition:
            used.append(used[-1] and condition.group(1).lower() == "not")
        elif re.match(r"\s*`else\b", line):
            used[-1] = used[-2] and not used[-1]
        elif re.match(r"\s*`endif\b", line):
            used.pop()
        elif used[-1] and not line.lstrip().startswith(("`", "#")):
            output.append(line)
    return "\n".join(output)


class Variable:
    def __init__(self, kind, name, count="", modifiers=()):
        self.kind, self.name, self.count, self.modifiers = kind, name, count, modifiers


class Function:
    def __init__(self, name, result, parameters, modifiers, index):
        self.name, self.result, self.parameters = name, result, parameters
        self.modifiers, self.index = modifiers, index


class Script:
    """The declarations of one class."""

    def __init__(self, path):
        self.name = path.stem
        self.parent = None
        self.modifiers = set()
        self.enums, self.structs, self.constants = [], [], {}
        self.variables, self.functions, self.delegates = [], [], []
        self.tokens = []
        self.path = path
        text = path.read_text(encoding="latin-1")
        header = re.search(r"^\s*class\s+(\w+)([^;]*);", re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S), re.M | re.I)
        if header:
            self.name = header.group(1)
            parent = re.search(r"\b(?:extends|expands)\s+(\w+)", header.group(2), re.I)
            self.parent = parent.group(1) if parent else None
            self.modifiers = {word.lower() for word in re.findall(r"\w+", header.group(2))}
        self.text = text

    def parse(self):
        text = preprocess(self.text)
        text = re.split(r"^\s*defaultproperties\b", text, flags=re.M | re.I)[0]
        self.tokens = TOKEN.findall(text[re.search(r"^\s*class\s[^;]*;", text, re.M | re.I).end():])
        self.at = 0
        while self.at < len(self.tokens):
            self.declaration()

    def next(self):
        self.at += 1
        return self.tokens[self.at - 1]

    def peek(self):
        return self.tokens[self.at].lower() if self.at < len(self.tokens) else ""

    def skip_block(self):
        depth = 0
        while self.at < len(self.tokens):
            token = self.next()
            depth += (token == "{") - (token == "}")
            if not depth:
                return

    def skip_brackets(self):
        depth, content = 0, []
        while True:
            token = self.next()
            depth += (token == "(") - (token == ")")
            if not depth:
                return content
            content.append(token)

    def words(self):
        """Modifiers in front of a declaration, and the number of a native function."""
        found, index = [], -1
        # After "var" the word Function is a type, and a function may be named like a modifier: Init().
        while self.peek() in MODIFIERS and not (
            "var" in found and self.peek() in FUNCTIONS
            or FUNCTIONS & set(found) and self.tokens[self.at + 1] == "("
        ):
            found.append(self.next().lower())
            if self.peek() == "(" and found[-1] in ("native", "var", "config", "operator"):
                content = self.skip_brackets()
                if found[-1] == "native":
                    index = int(content[-1])
        return found, index

    def kind(self):
        """A type. Gives (name, inner type or None)."""
        if self.peek() == "enum":
            name = self.enum()
            return name, None
        name = self.next()
        while self.peek() == "." and name[0] != "<":
            self.next()
            name = self.next()
        inner = None
        if self.peek() == "<" and name.lower() in ("array", "class", "map"):
            self.next()
            while self.peek() in MODIFIERS:
                self.next()
            inner = self.kind()
            if self.next() != ">":
                raise RuntimeError(f"{self.path}: unexpected type")
        return name, inner

    def enum(self):
        self.next()
        name = self.next()
        self.next()
        values = []
        while (token := self.next()) != "}":
            if token != ",":
                values.append(token)
        self.enums.append((name, values))
        return name

    def struct(self):
        self.next()
        modifiers = []
        while self.peek() in MODIFIERS:
            modifiers.append(self.next().lower())
        name, base, members = self.next(), None, []
        if self.peek() == "extends":
            self.next()
            base = self.next()
        self.next()
        while self.peek() != "}":
            words, _ = self.words()
            members += self.members(words)
        self.next()
        self.structs.append((name, base, members, modifiers))
        return name

    def members(self, words):
        kind = self.kind() if self.peek() != "struct" else (self.struct(), None)
        result = []
        while True:
            name, count = self.next(), ""
            if self.peek() == "[":
                self.next()
                count = self.next()
                self.next()
            result.append(Variable(kind, name, count, words))
            if self.next() == ";":
                return result

    def declaration(self):
        word = self.peek()
        if word == ";":
            self.next()
        elif word == "enum":
            self.enum()
        elif word == "struct":
            self.struct()
        elif word == "const":
            self.next()
            name = self.next()
            self.next()
            value = ""
            while (token := self.next()) != ";":
                value += token
            self.constants[name.lower()] = value
        elif word in ("cpptext", "replication", "cppstruct", "structcpptext"):
            self.next()
            self.skip_block()
        elif word in ("state", "auto"):
            self.state()
        else:
            start = self.at
            words, index = self.words()
            if self.peek() == "state":
                self.state()
            elif "var" in words:
                self.variables += self.members(words)
            elif FUNCTIONS & set(words):
                self.function(words, index)
            else:
                raise RuntimeError(f"{self.path}: unexpected {' '.join(self.tokens[start:start + 8])}")

    def state(self):
        while self.peek() not in ("{", ";"):
            self.next()
        if self.peek() == ";":
            self.next()
        else:
            self.skip_block()

    def function(self, words, index):
        result = None
        if self.tokens[self.at + 1] != "(":
            result = self.kind()
        name = self.next()
        while self.peek() != "(":
            name += self.next()
        self.next()
        parameters = []
        while self.peek() != ")":
            modifiers, _ = self.words()
            kind = self.kind()
            parameter, count = self.next(), ""
            if self.peek() == "[":
                self.next()
                count = self.next()
                self.next()
            parameters.append(Variable(kind, parameter, count, modifiers))
            if self.peek() == ",":
                self.next()
        self.next()
        if {"operator", "preoperator", "postoperator"} & set(words):
            name = "_".join((OPERATORS.get(name, name), "".join(parameter.kind[0].capitalize() for parameter in parameters)))
        function = Function(name, result, parameters, words, index)
        self.functions.append(function)
        if "delegate" in words:
            self.delegates.append(function)
        if self.peek() == "{":
            self.skip_block()
        else:
            self.next()


class Scripts:
    """All script classes, and what their names mean in C++."""

    def __init__(self):
        self.classes = {}
        self.packages = {}
        self.parsed = {}
        for path in sorted([*SOURCE.glob("**/Classes/*.uc"), *SCRIPTS.glob("*/Classes/*.uc")], key=lambda path: path.parts[-3:]):
            script = Script(path)
            self.classes.setdefault(script.name.lower(), script)
            self.packages.setdefault(path.parent.parent.name, []).append(script)
        text = "\n".join(script.text for script in self.classes.values())
        declared = [
            match
            for path in sorted([*SOURCE.glob("**/Inc/*.h"), *ORIGINAL.glob("*/Inc/*.h")])
            for match in re.findall(r"DECLARE_\w*CLASS\w*\(\s*(\w+)\s*,([^)]*)", path.read_text(encoding="latin-1"))
        ]
        self.intrinsic = {name.lower(): name for name, _ in declared}
        self.native_flags = {name.lower(): rest for name, rest in declared}
        self.enums = {name.lower() for name in re.findall(r"^\s*(?:var\b[^;{]*?)?enum\s+(\w+)", text, re.M | re.I)}
        self.structs = {
            name.lower(): name
            for name in re.findall(r"^\s*(?:var\b[^;{]*?)?struct\s+(?:(?:native|export|noexport|transient|init)\s+)*(\w+)", text, re.M | re.I)
        }

    def ancestors(self, script):
        while script:
            yield script
            script = self.classes.get((script.parent or "").lower())

    def class_name(self, name):
        script = self.classes.get(name.lower())
        if not script:
            return self.intrinsic.get("u" + name.lower(), "U" + name)  # Fonts and others that only exist in C++.
        actor = any(ancestor.name.lower() == "actor" for ancestor in self.ancestors(script))
        return ("A" if actor else "U") + script.name

    def cpp(self, kind, member=True):
        name, inner = kind
        low = name.lower()
        if low == "string":
            return "FStringNoInit" if member else "FString"
        if low == "array":
            return f"TArray{'NoInit' if member else ''}<{self.cpp(inner, False)}>"
        if low == "class" and inner:
            return "class UClass*"
        if low in PLAIN_TYPES:
            return PLAIN_TYPES[low]
        if low in self.enums:
            return "BYTE"
        if low in self.structs:
            return "F" + self.structs[low]
        return f"class {self.class_name(name)}*"


def wrap(first, pieces, indent):
    """Declarators of one type, in lines that are not too long."""
    lines, line = [], first
    for index, piece in enumerate(pieces):
        piece += ";" if index == len(pieces) - 1 else ","
        if line != first and len(line) + len(piece) > WIDTH:
            lines.append(line.rstrip())
            line = indent + piece + " "
        else:
            line += piece + " "
    return lines + [line.rstrip()]


class Header:
    def __init__(self, scripts, package):
        self.scripts, self.package, self.upper = scripts, package, package.upper()
        name = f"Inc/{package}Classes.h"
        self.path = next(SOURCE.glob(f"**/{name}"), ORIGINAL / package / name)
        self.old = self.path.read_text(encoding="latin-1")
        code = "\n".join(
            path.read_text(encoding="latin-1")
            for path in sorted([*SOURCE.glob(WRITTEN.get(package, f"**/{package}/*/*")), *(ORIGINAL if package == "Engine" else ORIGINAL / package).rglob("*")])
            if path.suffix in (".cpp", ".h") and path != self.path and "ThirdParty" not in path.parts
        ) + "\n".join(self.by_hand().values())
        self.called = set(re.findall(r"\b((?:event|delegate)\w+)\s*\(", code))
        self.named = set(re.findall(rf"\b{self.upper}_(\w+)", code))
        self.constants = set(re.findall(r"\bUCONST_(\w+)", code))

    def declared_elsewhere(self):
        """Classes of this package that another header declares, and the name of that header."""
        return {
            name: path.name
            for path in sorted(SOURCE.glob("**/Inc/*Classes.h"))
            if path != self.path
            for name in re.findall(rf"DECLARE_CLASS\(\s*(\w+)\s*,[^)]*\b{self.package}\)", path.read_text(encoding="latin-1"))
        }

    def by_hand(self):
        """The part of each class after DECLARE_CLASS."""
        return {
            match.group(1): match.group(2)
            for match in re.finditer(r"^\tDECLARE_CLASS\((\w+),[^\n]*\n(.*?)^\};", self.old, re.S | re.M)
        }

    def size(self, script, count):
        if not count or count.isdigit():
            return f"[{count}]" if count else ""
        for ancestor in self.scripts.ancestors(script):
            if not ancestor.tokens:
                ancestor.parse()
            if count.lower() in ancestor.constants:
                return f"[{self.size(script, ancestor.constants[count.lower()])[1:-1]}]"
        for other in self.scripts.classes.values():
            match = re.search(rf"^\s*const\s+{count}\s*=\s*(\d+)", other.text, re.M | re.I)
            if match:
                return f"[{match.group(1)}]"
        raise RuntimeError(f"{script.path}: unknown size {count}")

    def members(self, script, variables, plain=False, first=""):
        """Members, those of one type together. After a byte or bit field the next member needs its alignment, and so
        does the first one: otherwise g++ puts it behind the last byte of the parent class."""
        lines, group, last = [], None, "" if plain else first

        def flush():
            if group:
                lines.extend(wrap(f"\t{group[0]}\t", group[1], "\t\t"))

        for variable in variables:
            kind = self.scripts.cpp(variable.kind, not plain)
            if kind != "BITFIELD":
                pack = " GCC_PACK(4)" if last and last != kind and (last != "parent" or kind == "BYTE") else ""
                item = variable.name + self.size(script, variable.count) + pack
            else:
                pack = " GCC_PACK(4)" if last != kind else ""
                item = f"{variable.name}:1{pack}"
            last = kind if kind in ("BYTE", "BITFIELD") else ""
            if group and group[0] == kind and not pack and not kind.endswith("*"):
                group[1].append(item)
            else:
                flush()
                group = (kind, [item])
        flush()
        return lines

    def enum(self, name, values):
        prefix = values[0].split("_")[0] if "_" in values[0] else os.path.commonprefix(values)
        lines = [f"enum {name}", "{"]
        lines += [f"\t{value} = {index}," for index, value in enumerate(values + [f"{prefix or name}_MAX"])]
        return lines + ["};"]

    def struct(self, script, declared):
        name, base, members, modifiers = declared
        parent = f" : public F{self.scripts.structs[base.lower()]}" if base else ""
        plain = bool({"transient", "export"} & set(modifiers))
        lines = [f"struct {self.upper}_API F{name}{parent}", "{", *self.members(script, members, plain)]
        if "export" in modifiers:
            lines += [
                "",
                f"\tfriend FArchive& operator<<(FArchive& Ar, F{name}& Item)",
                "\t{",
                *textwrap.wrap(f"return Ar << {' << '.join('Item.' + member.name for member in members)};", WIDTH, initial_indent="\t\t", subsequent_indent="\t\t\t"),
                "\t}",
            ]
        return [*lines, "};", ""]

    def caller(self, function):
        """The function in C++ that calls an event or a delegate."""
        cpp = self.scripts.cpp
        kind = "delegate" if "delegate" in function.modifiers else "event"
        result = cpp(function.result, False) if function.result else "void"
        parameters, types, values = [], [result], []
        for parameter in function.parameters:
            of = cpp(parameter.kind, False)
            out = "out" in parameter.modifiers
            if parameter.count:
                parameters.append(f"{of}* {parameter.name}")
                types.append(f"Script::TArrayOf<{of}, {parameter.count}>")
            else:
                by_reference = of == "FString" or of.startswith("TArray<")
                parameters.append(f"{of}& {parameter.name}" if out else f"const {of}& {parameter.name}" if by_reference else f"{of} {parameter.name}")
                types.append(of + ("&" if out else ""))
            values.append(f", {parameter.name}")
        more = f", __{function.name}__Delegate" if kind == "delegate" else ""
        call = f"Script::{kind.capitalize()}<{', '.join(types)}>(this, {self.upper}_{function.name}{more}{''.join(values)});"
        return [
            f"\t{result} {kind}{function.name}({', '.join(parameters)})",
            f"\t{{ {'return ' if function.result else ''}{call} }}",
        ]

    def flags(self, script):
        """Flags that a class has itself or from its parents. Those of other packages say in C++ which they have."""
        names = []
        own = self.scripts.packages[self.package]
        for flag, title in (("transient", "CLASS_Transient"), ("config", "CLASS_Config"), ("nativereplication", "CLASS_NativeReplication")):
            for ancestor in self.scripts.ancestors(script):
                if ancestor not in own:
                    declared = self.scripts.native_flags.get(self.scripts.class_name(ancestor.name).lower())
                    if declared is None:
                        continue
                    if title in declared and flag != "nativereplication":
                        names.append(title)
                    break
                if not ancestor.tokens:
                    ancestor.parse()
                of_variables = {word.replace("global", "") for variable in ancestor.variables for word in variable.modifiers}
                if flag in ancestor.modifiers or flag == "config" and flag in of_variables:
                    names.append(title)
                    break
                if f"no{flag}" in ancestor.modifiers or f"not{flag}" in ancestor.modifiers or flag == "nativereplication":
                    break
        return " | ".join(names) or "0"

    def native_functions(self, script):
        return [
            function
            for function in reversed(script.functions)
            if "native" in function.modifiers and "delegate" not in function.modifiers
        ]

    def callers(self, script):
        """Events and delegates that native code calls. One that a class only overrides belongs to its parent."""
        above = set()
        for ancestor in list(self.scripts.ancestors(script))[1:]:
            if not ancestor.tokens:
                ancestor.parse()
            above |= {function.name.lower() for function in ancestor.functions}
        return [
            function
            for function in reversed(script.functions)
            if "native" not in function.modifiers
            and function.name.lower() not in above
            and {"event", "delegate"} & set(function.modifiers)
            and (("delegate" if "delegate" in function.modifiers else "event") + function.name) in self.called
        ]

    def write_class(self, script, by_hand):
        name = self.scripts.class_name(script.name)
        lines = []
        for enum in reversed(script.enums):
            lines += self.enum(*enum)
        for struct in script.structs:
            if "native" in struct[3]:
                lines += self.struct(script, struct)
        if lines and lines[-1]:
            lines.append("")
        constants = [
            f"#define UCONST_{word} {script.constants[word.lower()]}"
            for word in sorted(self.constants)
            if word.lower() in script.constants
        ]
        lines += constants + ([""] if constants else [])
        parent = self.scripts.class_name(script.parent)
        lines += [f"class {self.upper}_API {name} : public {parent}", "{", "public:"]
        delegates = [Variable(("delegate", None), f"__{function.name}__Delegate") for function in script.delegates]
        variables = [variable for variable in script.variables]
        lines += self.members(script, variables + delegates, first="parent")
        lines += [f"\tDECLARE_FUNCTION(exec{function.name});" for function in self.native_functions(script)]
        for function in self.callers(script):
            lines += self.caller(function)
        lines.append(f"\tDECLARE_CLASS({name}, {parent}, {self.flags(script)}, {self.package})")
        return "\n".join(lines) + "\n" + by_hand.get(name, "") + "};\n"

    def order(self):
        """Classes after those that they extend, otherwise in the order of the alphabet."""
        known = KNOWN.get(self.package, ())
        native = [
            script
            for script in self.scripts.packages[self.package]
            if ("native" in script.modifiers or script.name.lower() in known) and "noexport" not in script.modifiers
        ]
        native.sort(key=lambda script: script.name.lower())
        names = {script.name.lower() for script in native}

        def after(parent):
            for script in native:
                nearest = next((a.name.lower() for a in list(self.scripts.ancestors(script))[1:] if a.name.lower() in names), None)
                if nearest == parent:
                    yield script
                    yield from after(script.name.lower())

        return list(after(None))

    def text(self):
        by_hand = self.by_hand()
        order = self.order()
        lost = [name for name, part in by_hand.items() if part.strip() and name not in {self.scripts.class_name(script.name) for script in order}]
        if lost:
            raise RuntimeError(f"{self.path}: no script for {', '.join(lost)}, move or remove what is written by hand there")
        for script in order:
            if not script.tokens:
                script.parse()
        names = sorted(
            {function.name for script in order for function in self.callers(script)}
            | {
                function.name
                for script in order
                for function in script.functions
                if function.name in self.named
            }
        )
        start = self.old.index("AUTOGENERATE_NAME", self.old.index("#endif", self.old.index("#define AUTOGENERATE_FUNCTION"))) if names else None
        if start is None:
            start = self.old.index("#ifndef NAMES_ONLY", self.old.index("#define AUTOGENERATE_FUNCTION"))
        parts = [self.old[:start]]
        parts += [f"AUTOGENERATE_NAME({name})\n" for name in names]
        parts.append(("\n" if names else "") + "#ifndef NAMES_ONLY\n\n")
        elsewhere, included = self.declared_elsewhere(), set()
        classes = []
        for script in order:
            header = elsewhere.get(self.scripts.class_name(script.name))
            if not header:
                classes.append(self.write_class(script, by_hand))
            elif header not in included:
                included.add(header)
                classes.append(f'#include "{header}"\n')
        parts.append("\n".join(classes))
        parts.append("\n#endif\n\n")
        for script in sorted(order, key=lambda script: script.name.lower()):
            for function in self.native_functions(script):
                parts.append(f"AUTOGENERATE_FUNCTION({self.scripts.class_name(script.name)}, {function.index}, exec{function.name})\n")
        rest = self.old[self.old.index("\n#ifndef NAMES_ONLY\n#undef AUTOGENERATE_NAME"):]
        sizes = re.search(r"^#ifdef VERIFY_CLASS_SIZES\n(.*?)^#endif", rest, re.S | re.M)
        if sizes:
            listed = sorted(self.scripts.class_name(script.name) for script in order)
            rest = rest[:sizes.start(1)] + "".join(f"VERIFY_CLASS_SIZE_NODIE({name})\n" for name in listed) + rest[sizes.end(1):]
        return "".join(parts) + rest


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="change nothing, fail if the header does not fit the scripts")
    mode.add_argument("--print", action="store_true", dest="show", help="print the header instead of writing it")
    parser.add_argument("package", nargs="*", default=[*WRITTEN])
    arguments = parser.parse_args()
    if not arguments.show and set(arguments.package) - set(WRITTEN):
        parser.error(f"only --print works for packages other than {' and '.join(WRITTEN)}")
    if not (SCRIPTS / "Engine" / "Classes").is_dir():
        parser.error(f"there are no scripts in {SCRIPTS}")
    scripts = Scripts()
    failed = False
    for package in arguments.package:
        header = Header(scripts, package)
        text = header.text()
        if arguments.show:
            print(text, end="")
        elif text == header.old:
            print(f"{package}: the header fits the scripts")
        elif arguments.check:
            print(f"{package}: the header does not fit the scripts, run tools/script_header.py")
            failed = True
        else:
            header.path.write_text(text, encoding="latin-1")
            print(f"{package}: written")
    return failed


if __name__ == "__main__":
    sys.exit(main())
