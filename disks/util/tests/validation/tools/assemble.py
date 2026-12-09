"""Small two-pass source frontend for the installed, tested py65 assembler.

Supported directives: .org, .byte, .word, .text, .incbin, .include.
All expressions use integer arithmetic; <expr / >expr select low/high byte.
No executable downloads or platform-specific assembler are needed.
"""
import ast
import re
from pathlib import Path
from py65.assembler import Assembler
from py65.devices.mpu6502 import MPU


def expression(s, symbols, missing=False):
    s = s.strip()
    if s.startswith('<'):
        return expression(s[1:], symbols, missing) & 255
    if s.startswith('>'):
        return (expression(s[1:], symbols, missing) >> 8) & 255
    s = re.sub(r'\$([0-9a-fA-F]+)', r'0x\1', s)
    tree = ast.parse(s, mode='eval')
    for node in ast.walk(tree):
        if not isinstance(node, (ast.Expression, ast.Constant, ast.Name, ast.Load,
                                 ast.BinOp, ast.UnaryOp, ast.Add, ast.Sub, ast.Mult,
                                 ast.FloorDiv, ast.Mod, ast.BitAnd, ast.BitOr,
                                 ast.LShift, ast.RShift, ast.USub)):
            raise ValueError(f'Unsupported expression: {s}')
    names = {n.id for n in ast.walk(tree) if isinstance(n, ast.Name)}
    env = {n: symbols.get(n, 0x4000) if missing else symbols[n] for n in names}
    return eval(compile(tree, '<asm expression>', 'eval'), {'__builtins__': {}}, env)


def assemble(source, root):
    root = Path(root)

    def read(path):
        result = []
        for n, raw in enumerate(path.read_text().splitlines(), 1):
            line = raw.split(';', 1)[0].strip()
            if line.startswith('.include '):
                result += read(root / ast.literal_eval(line[9:].strip()))
            elif line:
                result.append((str(path.name), n, line))
        return result

    lines = read(Path(source))
    asm = Assembler(MPU())
    symbols = {}
    previous = None
    # Converge instruction lengths when forward labels become known.
    for phase in range(12):
        final = previous == symbols and phase > 0
        previous = dict(symbols)
        pc = origin = None
        output = bytearray()
        for filename, line_no, line in lines:
            try:
                if ':' in line and re.match(r'^\w+:', line):
                    label, line = line.split(':', 1)
                    symbols[label] = pc
                    line = line.strip()
                    if not line:
                        continue
                if re.match(r'^\w+\s*=', line):
                    key, value = line.split('=', 1)
                    symbols[key.strip()] = expression(value, symbols, not final)
                    continue
                op, _, operand = line.partition(' ')
                operand = operand.strip()
                if op == '.org':
                    dest = expression(operand, symbols, not final)
                    if origin is None:
                        pc = origin = dest
                    else:
                        if dest < pc:
                            raise ValueError(f'Section overlaps at ${pc:04x}')
                        output += bytes(dest - pc)
                        pc = dest
                    continue
                if op in ('.byte', '.word'):
                    values = [expression(x, symbols, not final) for x in operand.split(',')]
                    size = 1 if op == '.byte' else 2
                    data = b''.join((v & ((1 << (8 * size)) - 1)).to_bytes(size, 'little') for v in values)
                elif op == '.text':
                    data = ast.literal_eval(operand).encode('ascii')
                elif op == '.incbin':
                    data = (root / ast.literal_eval(operand)).read_bytes()
                else:
                    normalized = line
                    if operand and operand.lower() != 'a':
                        match = re.match(r'^(#)()(.+)()$', operand) if operand.startswith('#') else re.match(r'^(#?)(\(?)([^,)]+)(.*)$', operand)
                        pre, paren, term, tail = match.groups()
                        value = expression(term, symbols, not final)
                        if pre and not final:
                            value &= 255
                        if final and op.lower() in ('bcc', 'bcs', 'beq', 'bne', 'bmi', 'bpl', 'bvc', 'bvs'):
                            if not -128 <= value - pc - 2 <= 127:
                                raise ValueError(f'Branch out of range: {line}')
                        normalized = f'{op} {pre}{paren}${value & 65535:04x}{tail}'
                    data = bytes(asm.assemble(normalized, pc))
                output += data
                pc += len(data)
            except Exception as exc:
                raise ValueError(f'{filename}:{line_no}: {line}: {exc}') from exc
        if final:
            return origin, bytes(output), symbols
    raise ValueError('Assembly did not converge')
