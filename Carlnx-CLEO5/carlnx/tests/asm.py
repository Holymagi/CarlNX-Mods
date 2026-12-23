#!/usr/bin/env python3
"""tests/asm.py <source.txt> <script.cs>: a tiny assembler for test scripts.

  :label                      004E:                       a command by its number; 80D6: is its "not"
  5  -1  0x10  1.5            numbers                     @label     a label
  $100 $100s $100v            a global variable (its byte), as a number, a text of 8 or of 16
  0@ 0@s 0@v                  the same for a local one
  "text"  'TEXT8'             texts                       end        ends a list of arguments
  EXPT: NAME @label           a module's list with one function: right after the jump that a module starts with
"""
import re, struct, sys

out, labels, uses = bytearray(), {}, []
for number, line in enumerate(open(sys.argv[1]), 1):
    line = line.strip()
    if not line or line[0] == ';':
        continue
    if line[0] == ':':
        labels[line[1:]] = len(out)
        continue
    opcode, _, rest = line.partition(':')
    if opcode == 'EXPT':
        name, label = rest.split()
        out += b'\xff\x7f\xfe\0\0EXPT' + struct.pack('<i', len(name) + 7) + name.encode() + b'\0'
        uses.append((len(out), label[1:]))
        out += b'\0\0\0\0\0\0'
        continue
    out += struct.pack('<H', int(opcode, 16))
    for word in re.findall(r'"[^"]*"|\'[^\']*\'|;.*|\S+', rest):
        variable = re.fullmatch(r'(\$?)(\d+)(@?)([sv]?)', word)
        if word[0] == ';':
            break
        if word == 'end':
            out.append(0)
        elif word[0] == '"':
            out += bytes([14, len(word) - 2]) + word[1:-1].encode()
        elif word[0] == "'":
            out += b'\x09' + word[1:-1].encode().ljust(8, b'\0')
        elif word[0] == '@':
            uses.append((len(out) + 1, word[1:]))
            out += b'\x01\0\0\0\0'
        elif variable and (variable[1] or variable[3]):
            kind = {'': 2, 's': 10, 'v': 16}[variable[4]] + (not variable[1])
            out += struct.pack('<BH', kind, int(variable[2]))
        elif '.' in word:
            out += struct.pack('<Bf', 6, float(word))
        else:
            value = int(word, 0)
            out += struct.pack('<Bi', 1, value - (1 << 32) if value >= 1 << 31 else value)
for at, label in uses:
    struct.pack_into('<i', out, at, -labels[label])
open(sys.argv[2], 'wb').write(out)
