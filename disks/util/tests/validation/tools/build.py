"""Build the native bench and its independently calculated test vectors."""
from pathlib import Path
import hashlib
import json
import random
from assemble import assemble

ROOT = Path(__file__).resolve().parents[1]

# Capability gates: saved CAP_LO ($C00A) / CAP_HI ($C00B) and the bit mask.
# Bits are CAP_*_BIT in the Kawari hdl/common.vh (0-based; REGISTERS.md
# numbers them from 1).
GATES = {
    'hires': (0xc00a, 0x80),   # CAP_LO bit 7 CAP_HIRES_BIT
    'rgb': (0xc00a, 0x08),     # CAP_LO bit 3 CAP_CONFIG_RGB_BIT
    'luma': (0xc00a, 0x10),    # CAP_LO bit 4 CAP_CONFIG_LUMA_BIT (luma/phase/amplitude)
    'coproc': (0xc00b, 0x01),  # CAP_HI bit 0 CAP_COPROC_BIT
    'enhspr': (0xc00b, 0x02),  # CAP_HI bit 1 CAP_ENH_SPRITES_BIT
}

# Enhanced sprite registers (extra register overlay).
SPRITE_ENH, SPRITE_ENH_BASE_MSB, SPRITE_ENH_BASE0 = 0xe0, 0xe1, 0xe8


def enh_planes():
    """Screen 10 sprite: 24 pixels in eight 3-pixel bands of value 0-7, the
    same on every row. Returns planes 0, 1 and 2, 64 bytes each."""
    planes = []
    for plane in range(3):
        row = bytes(sum((((k * 8 + i) // 3) >> plane & 1) << (7 - i) for i in range(8)) for k in range(3))
        planes.append(row * 21 + b'\0')
    return planes


def enh_color(sprite, value):
    """Color index of an enhanced pixel on screen 10: the sprite's color
    register (= sprite number) picks the starting palette, the value one of
    the 8 entries after it (pixel_sequencer.v). Screen 10 sets flat extended
    palette entry f to color 1 + f % 15."""
    flat = ((sprite + (value >> 2)) & 7) * 4 + (value & 3)
    return 1 + flat % 15

# Composite luma/phase/amplitude readback patterns, two passes so a register
# stuck at its power-up value cannot pass by coincidence. Lumas stay at or
# above the documented blanking level 8; amplitudes stay in 1-15.
YUV_PATTERNS = [
    [8 + (c * 11 + 5) % 56 for c in range(16)] + [(c * 37 + 91) & 255 for c in range(16)] + [1 + (c * 5 + 2) % 15 for c in range(16)],
    [63 - (c * 11 + 5) % 56 for c in range(16)] + [(c * 37 + 91) & 255 ^ 0xff for c in range(16)] + [1 + (c * 5 + 9) % 15 for c in range(16)],
]


# Shown on the summary screen; change it for every published build.
BENCH_VERSION = '2026-12-11B'


class Bench:
    def __init__(self):
        self.code = []
        self.data = []
        self.cases = []
        self.serial = 0

    def emit(self, text):
        self.code.extend(text.strip().splitlines())

    def label(self, prefix):
        self.serial += 1
        return f'{prefix}_{self.serial}'

    def write(self, address, value):
        self.emit(f'lda #{value & 255}\nsta ${address:04x}')

    def word(self, address, value):
        self.write(address, value)
        self.write(address + 1, value >> 8)

    def table(self, values):
        label = self.label('data')
        self.data.append(label + ':')
        values = bytes(values)
        for pos in range(0, len(values), 32):
            self.data.append('.byte ' + ','.join(str(x) for x in values[pos:pos + 32]))
        return label

    def start(self, name, feature, gate=None):
        case_id = len(self.cases) + 1
        self.cases.append(dict(id=case_id, name=name, feature=feature, gate=gate))
        self.emit(f'; CASE {case_id}: {name}\ncase_{case_id}:\nlda #{case_id}\njsr begin_case')
        self.endlabel = self.label('endcase')
        # A gate may name several capabilities joined by '+'; all are needed.
        for name in (gate.split('+') if gate else []):
            address, mask = GATES[name]
            run = self.label('supported')
            self.emit(f'lda ${address:04x}\nand #{mask}\nbne {run}\nlda #3\nsta $f0\njmp {self.endlabel}\n{run}:')

    def end(self):
        self.emit(f'{self.endlabel}:\njsr end_case\ncase_{len(self.cases)}_done:')

    def check(self, address, value, mask=255):
        self.write(0xf1, value)
        self.word(0xf2, address)
        self.emit(f'lda ${address:04x}')
        if mask != 255:
            self.emit(f'and #{mask}')
        self.emit('jsr expect')

    def ptr(self, address, port=0, flags=0):
        self.write(0xd03f, flags)
        self.write(0xd035 + port, 0)
        self.word(0xd039 + 3 * port, address)

    def upload(self, address, values, port=0):
        values = bytes(values)
        self.ptr(address, port, 1 << (2 * port))
        for pos in range(0, len(values), 256):
            chunk = values[pos:pos + 256]
            table = self.table(chunk)
            loop = self.label('upload')
            self.emit(f'ldx #0\n{loop}:\nlda {table},x\nsta ${0xd03b + port*3:04x}\ninx')
            if len(chunk) != 256:
                self.emit(f'cpx #{len(chunk)}')
            self.emit(f'bne {loop}')

    def vfill(self, address, value, count):
        """Write count (1-256) copies of value to VRAM through port A."""
        self.ptr(address, 0, 1)
        loop = self.label('vfill')
        self.emit(f'lda #{value}\nldx #{count & 255}\n{loop}:\nsta $d03b\ndex\nbne {loop}')

    def verify(self, address, values, port=0):
        values = bytes(values)
        self.ptr(address, port, 1 << (2 * port))
        self.word(0xf2, address)
        for pos in range(0, len(values), 256):
            chunk = values[pos:pos + 256]
            table = self.table(chunk)
            self.write(0xf5, pos >> 8)
            loop = self.label('verify')
            self.emit(f'ldx #0\n{loop}:\nstx $f4\nlda {table},x\nsta $f1\nlda ${0xd03b+port*3:04x}\njsr expect\ninx')
            if len(chunk) != 256:
                self.emit(f'cpx #{len(chunk)}')
            self.emit(f'bne {loop}')

    def dma(self, op, dest, source, count, overlay=False):
        self.write(0xd03f, 15 | (32 if overlay else 0))
        self.word(0xd039, dest)
        self.word(0xd03c, source)
        self.word(0xd035, count)
        self.write(0xd03b, op)
        self.emit('jsr wait_dma')

    def ovcheck(self, reg, value, mask=255):
        self.write(0xf1, value)
        self.word(0xf2, reg)
        self.emit(f'lda #{reg}\njsr overlay_read')
        if mask != 255:
            self.emit(f'and #{mask}')
        self.emit('jsr expect')

    def ovwrite(self, reg, value):
        self.emit(f'lda #{reg}\nldx #{value}\njsr overlay_write')


def memory_tests(b):
    b.start('Firmware major 1 and minor 20', 'identity')
    b.check(0xc008, 1)
    b.check(0xc009, 20)
    b.end()
    # Fails on the first 1.20 build (fixed in the re-released 1.20, upstream
    # PR #49): the plain "VIC2" does not unlock again
    # after a deactivate. The bench then unlocks the safe way and goes on.
    b.start('Deactivate, ignore writes, and unlock VIC2 again (fails on the first 1.20 build)', 'activation')
    b.ptr(0x4321)
    b.write(0xd03b, 0x5a)
    b.write(0xd03f, 128)
    b.write(0xd03b, 0xa5)
    b.emit('jsr unlock_plain')
    b.ptr(0x4321)
    b.check(0xd03b, 0x5a)
    b.end()
    b.emit('jsr unlock')
    for seed in (0x55, 0xaa):
        component='low' if seed==0x55 else 'high'
        load='txa' if seed==0x55 else 'lda $f5'
        b.start(f'Full 64K address {component} XOR ${seed:02x}; A writes B reads', 'vram', 'hires')
        b.ptr(0, 0, 1)
        b.write(0xf5, 0)
        loop = b.label('full_write')
        b.emit(f'ldx #0\n{loop}:\n{load}\neor #{seed}\nsta $d03b\ninx\nbne {loop}\ninc $f5\nbne {loop}')
        b.ptr(0, 1, 4)
        b.word(0xf2, 0)
        b.write(0xf5, 0)
        loop = b.label('full_read')
        b.emit(f'ldx #0\n{loop}:\nstx $f4\n{load}\neor #{seed}\nsta $f1\nlda $d03e\njsr expect\ninx\nbne {loop}\ninc $f5\nbne {loop}')
        b.check(0xd03c, 0)
        b.check(0xd03d, 0)
        b.end()
    for port in (0, 1):
        for direction, flags, start, target in [('increment', 1, 0xffff, 0), ('decrement', 2, 0, 0xffff), ('decrement page', 2, 0x1200, 0x11ff)]:
            b.start(f'Port {"AB"[port]} {direction} wrap', 'ports', 'hires')
            b.ptr(start, port, flags << (port * 2))
            b.write(0xd03b + port * 3, 0x96)
            b.check(0xd039 + port*3, target & 255)
            b.check(0xd03a + port*3, target >> 8)
            b.end()
        b.start(f'Port {"AB"[port]} index addition and fixed pointer', 'ports', 'hires')
        b.ptr(0x12f0, port)
        b.write(0xd035 + port, 0x30)
        b.write(0xd03b + port*3, 0xc7)
        b.check(0xd039 + port*3, 0xf0)
        b.check(0xd03a + port*3, 0x12)
        b.verify(0x1320, [0xc7], 1-port)
        b.end()
    b.start('Overlay ignores port index; raw VRAM is independent', 'overlay', 'hires')
    b.upload(0xd0, [0x69])
    b.ovwrite(0xd0, 0x96)
    b.write(0xd035, 0x30)
    b.check(0xd03b, 0x96)
    b.verify(0xd0, [0x69])
    b.end()


def math_tests(b):
    vectors = [(0,0),(0,65535),(1,1),(255,257),(256,256),(32767,3),(32768,2),(65535,65535),(65535,256),(12345,37)]
    for op in range(4):
        for av, bv in vectors:
            if op & 1 and bv == 0:
                continue
            a = av if op < 2 or av < 32768 else av - 65536
            c = bv if op < 2 or bv < 32768 else bv - 65536
            if op & 1:
                q = (abs(a)//abs(c)) * (-1 if (a < 0) != (c < 0) else 1)
                r = a - q*c
                result = ((r & 65535) << 16) | (q & 65535)
            else:
                result = (a*c) & 0xffffffff
            b.start(f'{("UMUL","UDIV","SMUL","SDIV")[op]} {a}, {c}', 'math')
            for reg, val in zip(range(0xd02f,0xd033), [av >> 8,av & 255,bv >> 8,bv & 255]):
                b.write(reg, val)
            b.write(0xd033, op)
            b.emit('nop\n' * 32)
            for reg, val in zip(range(0xd02f,0xd033), result.to_bytes(4, 'big')):
                b.check(reg, val)
            b.check(0xd033, 0, 1)
            b.end()
    for op in (1,3):
        b.start(f'{"U" if op == 1 else "S"}DIV zero flag and next-operation clear', 'math')
        b.word(0xd031, 0)
        b.write(0xd033, op)
        b.emit('nop\n' * 32)
        b.check(0xd033, 1, 1)
        b.write(0xd033, 0)
        b.emit('nop\n' * 32)
        b.check(0xd033, 0, 1)
        b.end()


def dma_tests(b):
    rng = random.Random(120)
    for count in (1,2,255,256,257):
        b.start(f'Fill {count} bytes with guards', 'fill', 'hires')
        b.upload(0x41fe, bytes([0x39])*(count+4))
        b.dma(4, 0x4200, 0xa6, count)
        b.verify(0x41fe, b'99' + bytes([0xa6])*count + b'99')
        b.end()
    for op, name in [(1,'forward'), (2,'backward')]:
        b.start(f'Copy {name}, overlap, 257 bytes, guards', 'copy', 'hires')
        initial = bytes(rng.randrange(256) for _ in range(261))
        b.upload(0x4000, initial)
        expected = bytearray(initial)
        src, dst = (2,0) if op == 1 else (0,2)
        expected[dst:dst+257] = initial[src:src+257]
        b.dma(op, 0x4000+dst, 0x4000+src, 257)
        b.verify(0x4000, expected)
        b.end()
    b.start('VRAM copy crosses $ffff wrap', 'copy', 'hires')
    values = bytes(range(32))
    b.upload(0xfff0, values)
    b.dma(1, 0x5000, 0xfff0, 32)
    b.verify(0x5000, values)
    b.end()
    b.start('DMA completion IRQ reaches 6510 and acknowledges', 'dma-irq', 'hires')
    b.write(0xd019, 31)
    b.write(0xe8, 0)
    b.write(0xe9, 0)
    b.write(0xd01a, 16)
    b.emit('cli')
    b.dma(4, 0x5000, 0x5c, 257)
    b.emit('nop\n'*16 + 'sei')
    b.check(0xe8, 1)
    b.check(0xe9, 0x90, 0x90)
    b.check(0xd019, 0, 16)
    b.write(0xd01a, 0)
    b.end()
    b.start('DMA writes extended palette overlay, source remains raw VRAM', 'overlay-dma', 'hires')
    b.upload(0x5000, bytes(range(16)))
    b.dma(1, 0xd0, 0x5000, 16, True)
    for i in range(16):
        b.ovcheck(0xd0+i, i)
    b.end()
    for bank in range(4):
        b.start(f'DRAM to VRAM: CIA bank {bank}, CPU address high bits ignored', 'dram-dma', 'hires')
        # Save/restore a source page in each VIC bank. RAM under ROM is visible.
        src = bank*0x4000 + 0x0200
        # Main program/data may occupy $2000-$bfff. Save and restore test RAM.
        loop = b.label('save_dram')
        b.emit(f'ldx #0\n{loop}:\nlda ${src:04x},x\nsta $cf00,x\ntxa\neor #$a7\nsta ${src:04x},x\ninx\nbne {loop}')
        b.write(0xdd02, 3)
        b.write(0xdd00, 3-bank)
        b.dma(8, 0x5000, 0xc200, 256)
        restore = b.label('restore_dram')
        b.emit(f'ldx #0\n{restore}:\nlda $cf00,x\nsta ${src:04x},x\ninx\nbne {restore}')
        b.verify(0x5000, bytes(x^0xa7 for x in range(256)))
        b.cases[-1]['temporary_dram_page'] = src
        b.end()
    b.start('DRAM to VRAM bank 3 control with 14-bit source address', 'dram-dma', 'hires')
    b.emit('ldx #0\ndram_control_init:\ntxa\neor #$d3\nsta $e400,x\ninx\nbne dram_control_init')
    b.write(0xdd02,3)
    b.write(0xdd00,0)
    b.dma(8,0x5000,0x2400,256)
    b.verify(0x5000,bytes(x^0xd3 for x in range(256)))
    b.end()
    b.start('VRAM to DRAM with guard bytes in CIA bank 3', 'dram-dma', 'hires')
    values = bytes(x^0x6d for x in range(256))
    b.upload(0x5000, values)
    b.write(0xdd02, 3)
    b.write(0xdd00, 0)
    b.write(0xe0ff, 0x39)
    b.write(0xe200, 0x39)
    b.dma(16, 0x2100, 0x5000, 256)
    table = b.table(values)
    loop = b.label('verify_dram')
    b.word(0xf2, 0xe100)
    b.emit(f'ldx #0\n{loop}:\nstx $f4\nlda {table},x\nsta $f1\nlda $e100,x\njsr expect\ninx\nbne {loop}')
    b.check(0xe0ff, 0x39)
    b.check(0xe200, 0x39)
    b.write(0xdd00, 3)
    b.end()


def blit_model(source, dest, depth, sx, dx, width, height, ss, ds, flags):
    # Pixel array reference, deliberately independent of the emulator's shifter.
    ppb, mask = 8//depth, (1 << depth)-1
    out = bytearray(dest)
    for y in range(height):
        for x in range(width):
            si, di = y*ss+(sx+x)//ppb, y*ds+(dx+x)//ppb
            shs, shd = 8-depth*((sx+x)%ppb+1), 8-depth*((dx+x)%ppb+1)
            s, d = (source[si] >> shs)&mask, (out[di] >> shd)&mask
            if flags & 8 and s == ((flags >> 4)&mask):
                continue
            v = [s,s|d,s&d,s^d][flags&3]
            out[di] = (out[di] & ~(mask << shd)) | (v << shd)
    return out


def blit(b, depth, sx, dx, flags, width=9, height=3, ss=13, ds=17):
    b.write(0xd037, 0x60 if depth == 2 else 0x40)
    b.write(0xd03f, 15)
    for reg,val in [(0xd02f,width>>8),(0xd030,width&255),(0xd031,height>>8),(0xd032,height&255),(0xd035,0x40),(0xd036,0),(0xd039,sx),(0xd03a,0),(0xd03c,0),(0xd03d,ss),(0xd03b,32),(0xd02f,flags),(0xd035,0x50),(0xd036,0),(0xd039,dx),(0xd03d,ds),(0xd03b,64)]:
        b.write(reg,val)
    b.emit('jsr wait_blit')


def blitter_tests(b):
    rng = random.Random(6502)
    for depth in (4,2):
        for sx in range(8//depth):
            for dx in range(8//depth):
                flags = (sx+dx)%4
                b.start(f'{depth}bpp blit src-align {sx} dst-align {dx} rop {flags}, odd width/stride/guards', 'blitter', 'hires')
                source = bytes(rng.randrange(256) for _ in range(64))
                dest = bytes(rng.randrange(256) for _ in range(64))
                b.upload(0x4000, source)
                b.upload(0x5000, dest)
                blit(b, depth,sx,dx,flags)
                b.verify(0x5000, blit_model(source,dest,depth,sx,dx,9,3,13,17,flags))
                b.verify(0x4000, source)
                b.end()
        for flags in (0,1,2,3,8,0x18):
            b.start(f'{depth}bpp blit raster operation/transparency ${flags:02x}', 'blitter', 'hires')
            source = bytes([0x01,0x23,0x45,0x67,0x89,0xab,0xcd,0xef])*8
            dest = bytes([0xa5])*64
            b.upload(0x4000, source)
            b.upload(0x5000, dest)
            blit(b,depth,0,1,flags)
            b.verify(0x5000,blit_model(source,dest,depth,0,1,9,3,13,17,flags))
            b.end()


def coproc_tests(b):
    # Program uses VRAM ZP, stack, arithmetic, subroutine and a mailbox.
    # $9000: LDX #$ff; TXS; LDA #$35; STA $10; PHA; LDA #0;
    # PLA; CLC; ADC #7; STA $9100; LDX #$12; LDY #$34; JMP $9015.
    payload = bytes.fromhex('a2 ff 9a a9 35 85 10 48 a9 00 68 18 69 07 8d 00 91 a2 12 a0 34 4c 15 90')
    for speed in range(4):
        b.start(f'Coprocessor speed {speed}: reset vector, ZP, stack, ALU, mailbox and hold', 'coprocessor', 'coproc')
        b.ovwrite(0x22,1)
        b.upload(0x9000,payload)
        b.upload(0x9100,[0])
        b.ovwrite(0x20,0)
        b.ovwrite(0x21,0x90)
        b.ovwrite(0x2b,speed)
        b.ovcheck(0x2b,speed)
        b.ovwrite(0x22,0)
        b.ptr(0x9100)
        loop, done = b.label('cp_poll'),b.label('cp_done')
        b.emit(f'ldx #0\nldy #0\n{loop}:\nlda $d03b\ncmp #$3c\nbeq {done}\ndex\nbne {loop}\ndey\nbne {loop}\n{done}:')
        b.ovwrite(0x22,8)
        b.ovcheck(0x2a,3,3)
        b.ovcheck(0x23,0x3c)
        b.ovcheck(0x24,0x12)
        b.ovcheck(0x25,0x34)
        b.ovcheck(0x26,0xff)
        b.verify(0x9100,[0x3c])
        b.verify(0x10,[0x35])
        b.ovwrite(0x22,1)
        b.end()
    b.start('Coprocessor IRQ, NMI edge behavior and VRAM vectors', 'coprocessor', 'coproc')
    b.ovwrite(0x22,1)
    b.upload(0x9000,bytes.fromhex('d8 58 ee 00 91 4c 02 90'))
    b.upload(0x9200,bytes.fromhex('48 a9 5a 8d 01 91 68 40'))
    b.upload(0x9300,bytes.fromhex('ee 02 91 40'))
    b.upload(0xfffa,bytes.fromhex('00 93'))
    b.upload(0xfffe,bytes.fromhex('00 92'))
    b.upload(0x9100,[0,0,0])
    b.ovwrite(0x20,0)
    b.ovwrite(0x21,0x90)
    b.ovwrite(0x22,0)
    b.emit('jsr frame_wait')
    b.ovwrite(0x22,2)
    b.emit('jsr frame_wait')
    b.ovwrite(0x22,0)
    b.ovwrite(0x22,4)
    b.emit('jsr frame_wait\njsr frame_wait')
    b.ovwrite(0x22,12)
    b.verify(0x9101,[0x5a,1])
    b.ovwrite(0x22,0)
    b.ovwrite(0x22,4)
    b.emit('jsr frame_wait')
    b.ovwrite(0x22,8)
    b.verify(0x9102,[2])
    b.ovwrite(0x22,1)
    b.end()
    b.start('Coprocessor sees host port and DMA writes while running', 'coprocessor', 'coproc')
    b.ovwrite(0x22,1)
    b.upload(0x9000,bytes.fromhex('ad 00 91 8d 01 91 4c 00 90'))
    b.upload(0x9100,[0x5a,0])
    b.ovwrite(0x20,0)
    b.ovwrite(0x21,0x90)
    b.ovwrite(0x22,0)
    b.emit('jsr frame_wait')
    b.ovwrite(0x22,8)
    b.verify(0x9101,[0x5a])
    b.ovwrite(0x22,0)
    b.upload(0x9100,[0xa5])
    b.emit('jsr frame_wait')
    b.ovwrite(0x22,8)
    b.verify(0x9101,[0xa5])
    b.ovwrite(0x22,0)
    b.dma(4,0x9100,0x3c,1)
    b.emit('jsr frame_wait')
    b.ovwrite(0x22,8)
    b.verify(0x9101,[0x3c])
    b.ovwrite(0x22,1)
    b.end()


def palette_tests(b):
    b.start('RGB palette 48 channel registers read back independently', 'rgb-palette', 'rgb')
    for color in range(16):
        for channel in range(3):
            b.ovwrite(0x40+color*4+channel,(color*7+channel*19)&63)
    for color in range(16):
        for channel in range(3):
            b.ovcheck(0x40+color*4+channel,(color*7+channel*19)&63)
    b.end()


def yuv_palette_tests(b):
    # Last case, so the IDs of the original 116 cases stay unchanged.
    b.start('Composite luma/phase/amplitude 48 registers read back independently, then restored', 'yuv-palette', 'luma')
    for n,pattern in enumerate(YUV_PATTERNS):
        table=b.table(pattern)
        b.emit(f'ldy #0\nyuv_write_{n}:\ntya\nclc\nadc #$a0\nldx {table},y\njsr overlay_write\niny\ncpy #48\nbne yuv_write_{n}')
        # $F2/3 = register, $F4 = pattern pass.
        b.write(0xf3,0)
        b.write(0xf4,n)
        b.emit(f'ldy #0\nyuv_check_{n}:\nlda {table},y\nsta $f1\ntya\nclc\nadc #$a0\nsta $f2\njsr overlay_read\njsr expect\niny\ncpy #48\nbne yuv_check_{n}')
    # Values saved at start-up ($CE50-$CE7F); also restored by the summary.
    b.emit('jsr restore_yuv')
    b.write(0xf4,2)
    b.emit('ldy #0\nyuv_restored:\nlda $ce50,y\nsta $f1\ntya\nclc\nadc #$a0\nsta $f2\njsr overlay_read\njsr expect\niny\ncpy #48\nbne yuv_restored')
    b.end()


def badline_tests(b):
    b.start('Hires badline suppression increases available 6510 loop iterations', 'badlines', 'hires')
    b.write(0xd011,0x1b)
    for mode in (0x58,0x50):
        b.write(0xd037,mode)
        b.emit('jsr frame_wait')
        b.write(0xe4,0)
        b.write(0xe5,0)
        loop,nocarry=b.label('measure'),b.label('measure_no_carry')
        b.emit(f'{loop}:\ninc $e4\nbne {nocarry}\ninc $e5\n{nocarry}:\nlda $d011\nbpl {loop}')
        if mode==0x58:
            b.emit('lda $e4\nsta $e6\nlda $e5\nsta $e7')
    good,done=b.label('badline_good'),b.label('badline_done')
    b.emit(f'lda $e5\ncmp $e7\nbcc {done}\nbne {good}\nlda $e4\ncmp $e6\nbcc {done}\nbeq {done}\n{good}:\nlda #1\nbne {done}_check\n{done}:\nlda #0\n{done}_check:\npha')
    b.write(0xf1,1)
    b.word(0xf2,0xd037)
    b.emit('pla\njsr expect')
    b.write(0xd011,0)
    b.end()


def collision_tests(b):
    b.write(0xdd02,3)
    b.write(0xdd00,3)
    # Filled sprite at (24,80), first visible pixel under the display window.
    b.emit('ldx #62\nlda #$ff\nsprite_init:\nsta $3000,x\ndex\nbpl sprite_init')
    b.write(0x07f8,0xc0)
    b.write(0x07f9,0xc0)
    b.write(0xd018,0x14)
    b.write(0xd016,8)
    b.write(0xd011,0x1b)
    b.write(0xd010,0)
    b.write(0xd017,0)
    b.write(0xd01c,0)
    b.write(0xd01d,0)
    for mode,byte in [(0x50,0x11),(0x70,0x55),(0x90,0x11)]:
        for background,expected in [(0,1),(1,0)]:
            b.start(f'Hires collision mode ${mode:02x}, pixel 1, background {background}', 'hires-collision', 'hires')
            b.write(0xd015,0)
            b.dma(4,0,byte,32000)
            b.write(0xd038,0)
            b.write(0xd037,mode)
            b.write(0xd021,background)
            b.word(0xd000,24 | (80<<8))
            b.write(0xd015,1)
            b.emit('jsr frame_wait\njsr frame_wait\nlda $d01f')
            b.write(0xd019,2)
            b.emit('jsr frame_wait\njsr frame_wait')
            b.check(0xd01f,expected,1)
            b.check(0xd019,2 if expected else 0,2)
            b.end()
    b.start('Sprite/sprite collision in hires; behind-background priority still collides', 'hires-collision', 'hires')
    b.write(0xd021,0)
    b.write(0xd01b,3)
    b.word(0xd002,24 | (80<<8))
    b.write(0xd015,3)
    b.emit('lda $d01e\nlda $d01f\njsr frame_wait\njsr frame_wait')
    b.check(0xd01e,3,3)
    b.check(0xd01f,3,3)
    b.write(0xd015,0)
    b.write(0xd01b,0)
    b.write(0xd011,0)
    b.end()


def enh_sprite_setup(b):
    """Text mode in VIC bank 0. Sprite 1 is solid (pointer $0d, $0340);
    sprite 0 (pointer $0e, $0380) has an empty plane 0, so it can only be
    opaque if its extra planes are fetched. Both at the same place, so a
    sprite/sprite collision in $D01E shows whether sprite 0 has pixels."""
    b.write(0xd015, 0)
    b.write(0xdd02, 3)
    b.write(0xdd00, 3)
    b.write(0xd018, 0x14)
    b.write(0xd016, 8)
    b.write(0xd037, 0)
    b.write(0xd038, 0)
    b.write(0xd011, 0x1b)
    for reg in (0xd010, 0xd017, 0xd01b, 0xd01c, 0xd01d):
        b.write(reg, 0)
    fill = b.label('enh_sprite_fill')
    b.emit(f'ldx #63\n{fill}:\nlda #$ff\nsta $0340,x\nlda #0\nsta $0380,x\ndex\nbpl {fill}')
    b.write(0x07f8, 0x0e)
    b.write(0x07f9, 0x0d)
    b.word(0xd000, 104 | (100 << 8))
    b.word(0xd002, 104 | (100 << 8))


def enh_regs(b, enable=0, base0=0):
    b.ovwrite(SPRITE_ENH_BASE0, base0 & 255)
    b.ovwrite(SPRITE_ENH_BASE_MSB, base0 >> 8)
    b.ovwrite(SPRITE_ENH, enable)


def enh_collide(b, expected):
    """Show sprites 0 and 1, clear $D01E, then expect bits 0-1 = expected."""
    b.write(0xd015, 3)
    b.emit('jsr frame_wait\njsr frame_wait\nlda $d01e\njsr frame_wait\njsr frame_wait')
    b.check(0xd01e, expected, 3)
    b.write(0xd015, 0)


def enh_sprite_tests(b):
    regs = [SPRITE_ENH, SPRITE_ENH_BASE_MSB] + [SPRITE_ENH_BASE0 + n for n in range(8)]
    b.start('Enhanced sprite registers $E0, $E1, $E8-$EF read back independently', 'enh-sprites', 'enhspr')
    for invert in (0, 0xff):
        values = [(0xa5, 0x3c)[i] if i < 2 else ((i - 2) * 0x25 + 0x13) & 255 for i in range(10)]
        for reg, value in zip(regs, values):
            b.ovwrite(reg, value ^ invert)
        for reg, value in zip(regs, values):
            b.ovcheck(reg, value ^ invert)
    for reg in regs:
        b.ovwrite(reg, 0)
    b.end()

    # Sprite 0 uses pointer $0e. Its planes 1 and 2 are in the 128 byte
    # VRAM block (base + pointer) & 511.
    b.start('Enhanced sprite: plane 1 alone is opaque; not without SPRITE_ENH', 'enh-sprites', 'enhspr')
    enh_sprite_setup(b)
    b.vfill(0x0e * 128, 0xff, 64)
    b.vfill(0x0e * 128 + 64, 0, 64)
    enh_regs(b, 0)
    enh_collide(b, 0)
    enh_regs(b, 1)
    enh_collide(b, 3)
    enh_regs(b, 0)
    b.end()

    # Base $120 + pointer $0e = block $12e. Clear the blocks a core would
    # read if it dropped bit 8 ($02e) or the low byte ($10e) of the base, or
    # ignored it ($00e).
    b.start('Enhanced sprite: plane 2 alone, 9-bit base ($E1 bit 0 + $E8)', 'enh-sprites', 'enhspr')
    enh_sprite_setup(b)
    for block in (0x00e, 0x02e, 0x10e, 0x12e):
        b.vfill(block * 128, 0, 128)
    b.vfill(0x12e * 128 + 64, 0xff, 64)
    enh_regs(b, 1, 0x120)
    enh_collide(b, 3)
    b.end()

    b.start('Enhanced sprite: multicolor bit set means a legacy fetch (planes 1-2 ignored)', 'enh-sprites', 'enhspr')
    b.write(0xd01c, 1)
    enh_collide(b, 0)
    b.write(0xd01c, 0)
    enh_collide(b, 3)
    enh_regs(b, 0)
    b.end()

    # vicii.v: while the extensions are off SPRITE_ENH is held at 0, so it
    # must be set again after the next unlock. The bases are kept.
    b.start('Enhanced sprite: deactivate clears SPRITE_ENH, keeps the bases', 'enh-sprites', 'enhspr')
    enh_regs(b, 0x81, 0x15a)
    b.write(0xd03f, 0x80)
    b.emit('jsr unlock')
    b.ovcheck(SPRITE_ENH, 0)
    b.ovcheck(SPRITE_ENH_BASE0, 0x5a)
    b.ovcheck(SPRITE_ENH_BASE_MSB, 1)
    enh_regs(b, 0)
    b.end()


def enh_hires_tests(b):
    """Plane fetches while a hires mode uses video RAM for its display. The
    planes sit above the 32000-byte bitmap: base $ec + pointer $0e = block
    $fa ($7d00). Plane 1 alone, then plane 2 alone."""
    for mode, name in ((0x50, '320x200x16'), (0x10, '80-column text')):
        b.start(f'Enhanced sprite planes 1 and 2 fetched with {name} hires on', 'enh-sprites', 'enhspr+hires')
        enh_sprite_setup(b)
        b.write(0xd037, mode)
        enh_regs(b, 1, 0xec)
        for plane in (1, 2):
            b.vfill(0x7d00, 0xff if plane == 1 else 0, 64)
            b.vfill(0x7d40, 0xff if plane == 2 else 0, 64)
            enh_collide(b, 3)
        enh_regs(b, 0)
        b.write(0xd037, 0)
        b.end()


def visual_tests(b):
    b.emit('visual_dispatch:')
    for index in range(1,12):
        nxt = b.label('visual_next')
        b.emit(f'lda $e0\ncmp #{index}\nbne {nxt}')
        if index >= 10:
            # Screens 10-11 need enhanced sprites (CAP_HI bit 1); 11 also hires.
            b.emit(f'lda $c00b\nand #2\nbeq {nxt}')
        if index == 11:
            b.emit(f'lda $c00a\nbpl {nxt}')
        b.emit(f'jmp visual_{index}\n{nxt}:')
    b.emit('jmp summary')
    modes = [0x10,0x30,0x50,0x70,0x90,0xe0,0x50,0x50]
    for index,mode in enumerate(modes,1):
        b.emit(f'visual_{index}:')
        b.write(0xd015,0)
        b.write(0xd037,0)
        b.write(0xd011,0)
        b.write(0xd020,index)
        b.write(0xd021,0)
        b.write(0xd038,0)
        # Known, distinct, full-range RGB palette. Restore on return to summary.
        b.emit('jsr test_palette')
        b.dma(4,0,0,65535)
        if index == 1:
            # Self-contained font: character n displays n's bit pattern on
            # each of its 8 rows. Attributes exercise all four text flags.
            # Runtime expand avoids storing 4K of font bytes in the PRG.
            b.ptr(0,flags=1)
            b.write(0xef,0)
            b.emit('ldy #2\nldx #0\nfont_outer:\ntxa\neor $ef\nsta $ed\nlda #8\nsta $ee\nfont_row:\nlda $ed\nsta $d03b\ndec $ee\nbne font_row\ninx\nbne font_outer\nlda #$ff\nsta $ef\ndey\nbne font_outer')
            b.write(0xd037,0)
            # Matrix $1000, color $1800; 2000 cells + 48 padding.
            b.ptr(0x1000,flags=1)
            b.emit('ldy #8\nldx #0\ntext_matrix:\ntxa\nsta $d03b\ninx\nbne text_matrix\ndey\nbne text_matrix')
            b.ptr(0x1800,flags=1)
            b.emit('ldy #8\nldx #0\ntext_colors:\ntxa\nsta $d03b\ninx\nbne text_colors\ndey\nbne text_colors')
            b.write(0xd038,0x32)
            b.ovwrite(0x85,0xff)
            b.ovwrite(0x86,0xff)
        elif index == 2:
            # Pixel bitmap $4000, color cells $0000.
            line = bytes([0x81,0x42,0x24,0x18,0xff,0,0xaa,0x55])*10
            b.ptr(0x4000,flags=1)
            table=b.table(line)
            b.emit(f'ldy #200\ncell_rows:\nldx #0\ncell_line:\nlda {table},x\nsta $d03b\ninx\ncpx #80\nbne cell_line\ndey\nbne cell_rows')
            b.ptr(0,flags=1)
            b.emit('ldy #8\nldx #0\ncell_colors:\ntxa\nand #15\nsta $d03b\ninx\nbne cell_colors\ndey\nbne cell_colors')
            b.write(0xd038,1)
        elif index == 6:
            # Character = 00 01 10 11, repeated on eight scanlines.
            b.emit('ldx #7\nlda #$1b\nenh_font:\nsta $2000,x\ndex\nbpl enh_font')
            b.emit('ldx #0\nenh_screen:\nlda #0\nsta $0400,x\nsta $0500,x\nsta $0600,x\nsta $0700,x\ntxa\nand #15\nsta $d800,x\nsta $d900,x\nsta $da00,x\nsta $db00,x\ninx\nbne enh_screen')
            for p in range(8):
                entries=[(p*2+e)&15 for e in range(4)]
                b.ovwrite(0xd0+2*p,entries[0]|entries[1]<<4)
                b.ovwrite(0xd1+2*p,entries[2]|entries[3]<<4)
            b.write(0xd018,0x18)
            b.write(0xd016,0x18)
        else:
            depth = 2 if index == 4 else 4
            width = 160 if index == 5 else (640 if depth==2 else 320)
            pixels = [((x//max(1,width//16))&((1<<depth)-1)) for x in range(width)]
            ppb=8//depth
            line=bytes(sum(pixels[x+i] << (8-depth*(i+1)) for i in range(ppb)) for x in range(0,width,ppb))
            table=b.table(line)
            b.ptr(0,flags=1)
            b.emit(f'ldy #184\npacked_rows_{index}:\nldx #0\npacked_line_{index}:\nlda {table},x\nsta $d03b\ninx\ncpx #{len(line)}\nbne packed_line_{index}\ndey\nbne packed_rows_{index}')
            b.emit('ldy #8')
            ruler_loop=b.label('ruler_pair')
            b.emit(ruler_loop+':')
            for parity in (0,1):
                mask=(1<<depth)-1
                px=[(x&mask) if parity==0 else mask-(x&mask) for x in range(width)]
                ruler=bytes(sum(px[x+i] << (8-depth*(i+1)) for i in range(ppb)) for x in range(0,width,ppb))
                tab=b.table(ruler); loop=b.label('ruler_row')
                b.emit(f'ldx #0\n{loop}:\nlda {tab},x\nsta $d03b\ninx\ncpx #{len(ruler)}\nbne {loop}')
            b.emit(f'dey\nbne {ruler_loop}')
            if index==7:
                b.emit('ldx #62\nlda #$ff\nvisual_sprite_init:\nsta $3000,x\ndex\nbpl visual_sprite_init')
                b.write(0x07f8,0xc0)
                b.write(0xd000,24+80)
                b.write(0xd001,100)
                b.write(0xd027,1)
                b.write(0xd015,1)
            if index==8:
                # Palette ramp across frames; SPACE restores summary palette.
                b.ovwrite(0x40+4,63)
                b.ovwrite(0x40+5,63)
                b.ovwrite(0x40+6,63)
        b.write(0xd03f,0)
        b.write(0xd037,mode)
        b.write(0xd011,0x1b)
        if index!=6:
            b.write(0xd016,8)
        b.emit('jsr frame_wait\njsr frame_wait\njmp visual_ready')
    # Screen 9: composite palette change in standard 40-column text mode, so
    # boards without hires (CAP_LO bit 7) can show it too. 16 bars of reverse
    # spaces in colors 0-15; color 1 then gets luma 48, phase $50 (about 113
    # degrees) and amplitude 12, turning white into a mid-level saturated
    # color everywhere. Needs CAP_LO bit 4; otherwise the bars stay unchanged.
    b.emit('visual_9:')
    b.write(0xd015,0)
    b.write(0xd037,0)
    b.write(0xd038,0)
    b.write(0xd011,0)
    b.write(0xd020,9)
    b.write(0xd021,0)
    # Start from the board's start-up palettes, not screen 8's test palette.
    b.emit('jsr restore_palettes')
    bars=b.table([x*16//40 for x in range(40)])
    b.write(0xed,0)
    b.write(0xee,0xd8)
    b.write(0xeb,0)
    b.write(0xec,0x04)
    b.emit(f'ldx #25\nyuv_bar_row:\nldy #39\nyuv_bar_col:\nlda {bars},y\nsta ($ed),y\nlda #$a0\nsta ($eb),y\ndey\nbpl yuv_bar_col\nclc\nlda $ed\nadc #40\nsta $ed\nsta $eb\nbcc yuv_bar_next\ninc $ee\ninc $ec\nyuv_bar_next:\ndex\nbne yuv_bar_row')
    b.emit('lda $c00a\nand #$10\nbeq yuv_screen_fixed')
    b.ovwrite(0xa1,48)
    b.ovwrite(0xb1,0x50)
    b.ovwrite(0xc1,12)
    b.emit('yuv_screen_fixed:')
    b.write(0xd03f,0)
    b.emit('lda $dd00\nora #3\nsta $dd00')
    b.write(0xd018,0x14)
    b.write(0xd016,8)
    b.write(0xd011,0x1b)
    b.emit('jsr frame_wait\njsr frame_wait\njmp visual_ready')
    # Screens 10 and 11: enhanced sprites. Every sprite shows values 0-7 in
    # 3-pixel bands (0 is transparent); sprite n has color register n, so
    # each starts at a different extended palette. Sprites 0-3 normal size,
    # 4-7 expanded in X and Y. Planes 1-2 in block $0f + base $ec = $fb
    # ($7d80), clear of a 32000-byte bitmap. Screen 10: over a blank
    # 40-column text screen. Screen 11 (needs hires too): the same sprites
    # over 320x200x16 stripes (colors 6 and 14, 8 pixels wide).
    b.emit('visual_10:')
    b.write(0xd020,10)
    b.emit('jsr enh_visual_common')
    b.write(0xd011,0x1b)
    b.write(0xd015,0xff)
    b.emit('jsr frame_wait\njsr frame_wait\njmp visual_ready')
    b.emit('visual_11:')
    b.write(0xd020,11)
    b.emit('jsr enh_visual_common')
    stripes=b.table(([0x66]*4+[0xee]*4)*20)
    b.ptr(0,flags=1)
    b.emit(f'ldy #200\nenh_stripe_rows:\nldx #0\nenh_stripe_line:\nlda {stripes},x\nsta $d03b\ninx\ncpx #160\nbne enh_stripe_line\ndey\nbne enh_stripe_rows')
    b.write(0xd03f,0)
    b.write(0xd037,0x50)
    b.write(0xd011,0x1b)
    b.write(0xd015,0xff)
    b.emit('jsr frame_wait\njsr frame_wait\njmp visual_ready')
    b.emit('visual_ready:\nnop\njmp menu_loop')
    b.emit('enh_visual_common:')
    b.write(0xd015,0)
    b.write(0xd037,0)
    b.write(0xd038,0)
    b.write(0xd011,0)
    b.write(0xd021,0)
    b.emit('jsr test_palette')
    flat=[1+f%15 for f in range(32)]
    for p in range(8):
        b.ovwrite(0xd0+2*p,flat[p*4]|flat[p*4+1]<<4)
        b.ovwrite(0xd1+2*p,flat[p*4+2]|flat[p*4+3]<<4)
    b.emit('ldx #0\nenh_screen_clear:\nlda #$20\nsta $0400,x\nsta $0500,x\nsta $0600,x\nsta $0700,x\nlda #1\nsta $d800,x\nsta $d900,x\nsta $da00,x\nsta $db00,x\ninx\nbne enh_screen_clear')
    p0,p1,p2=enh_planes()
    plane0=b.table(p0)
    b.emit(f'ldx #63\nenh_plane0:\nlda {plane0},x\nsta $03c0,x\ndex\nbpl enh_plane0')
    b.upload(0xfb*128,p1+p2)
    for n in range(8):
        b.ovwrite(SPRITE_ENH_BASE0+n,0xec)
    b.ovwrite(SPRITE_ENH_BASE_MSB,0)
    b.ovwrite(SPRITE_ENH,0xff)
    for n in range(8):
        b.write(0x07f8+n,0x0f)
        b.write(0xd027+n,n)
        b.write(0xd000+2*n,24+16+(n&3)*64)
        b.write(0xd001+2*n,50+(40 if n<4 else 100))
    for reg,value in ((0xd010,0),(0xd017,0xf0),(0xd01d,0xf0),(0xd01c,0),(0xd01b,0)):
        b.write(reg,value)
    b.write(0xd03f,0)
    b.emit('lda $dd00\nora #3\nsta $dd00')
    b.write(0xd018,0x14)
    b.write(0xd016,8)
    b.emit('rts')
    # Screens 1-8, 10 and 11: known, distinct, full-range RGB palette (R, G, B
    # at $40 + 4 * color; the fourth byte of each color is left alone).
    rgb=b.table([v for c in range(16) for v in ((c&3)*21,((c>>2)&3)*21,((c*3)&3)*21,0)])
    b.emit(f'test_palette:\nldy #0\ntest_palette_loop:\ntya\nand #3\ncmp #3\nbeq test_palette_skip\ntya\nclc\nadc #$40\nldx {rgb},y\njsr overlay_write\ntest_palette_skip:\niny\ncpy #64\nbne test_palette_loop\nrts')


def disk_image(prg):
    sectors=[0]+[21]*17+[19]*7+[18]*6+[17]*5
    def off(t,s): return (sum(sectors[1:t])+s)*256
    out=bytearray(174848)
    used={(18,0),(18,1)}
    free=[(t,s) for t in range(1,36) if t!=18 for s in range(sectors[t])]
    chain=free[:(len(prg)+253)//254]
    for n,(t,s) in enumerate(chain):
        used.add((t,s)); data=prg[n*254:n*254+254]; p=off(t,s)
        out[p:p+2]=bytes(chain[n+1]) if n+1<len(chain) else bytes([0,len(data)+1])
        out[p+2:p+2+len(data)]=data
    p=off(18,1)
    out[p:p+2]=bytes([0,255]); out[p+2:p+5]=bytes([0x82,*chain[0]])
    out[p+5:p+21]=b'KAWARI-TEST'.ljust(16,b'\xa0')
    out[p+30:p+32]=len(chain).to_bytes(2,'little')
    p=off(18,0); out[p:p+4]=bytes([18,1,0x41,0])
    for t in range(1,36):
        ss=[s for s in range(sectors[t]) if (t,s) not in used]; pos=p+4*t
        out[pos]=len(ss)
        for s in ss: out[pos+1+s//8] |= 1<<(s%8)
    out[p+0x90:p+0xa0]=b'KAWARI BENCH'.ljust(16,b'\xa0')
    out[p+0xa0:p+0xab]=b'\xa0\xa0KT\xa02A\xa0\xa0\xa0\xa0'
    return out


def main():
    build=ROOT/'build'; build.mkdir(exist_ok=True)
    b=Bench(); b.emit('tests:')
    memory_tests(b); math_tests(b); dma_tests(b); blitter_tests(b); coproc_tests(b); palette_tests(b); badline_tests(b); collision_tests(b); yuv_palette_tests(b); enh_sprite_tests(b); enh_hires_tests(b)
    b.write(0xc004,1)
    b.emit('jmp summary')
    visual_tests(b)
    rows={0:'KAWARI 1.20 VALIDATION BENCH',1:'VERSION '+BENCH_VERSION,2:'COUNTS AND IDS ARE HEXADECIMAL',5:'PASSED:',6:'FAILED:',7:'SKIPPED:',8:'STATE:',10:'FIRMWARE:',11:'CAP LO/HI:',13:'FIRST FAIL:',15:'STATE 01=COMPLETE 02=NO KAWARI',16:'      03=TIMEOUT - RESET TO RETRY',18:'SPACE: NEXT VISUAL / SUMMARY',19:'80COL,640CELL,320X16,640X4,160X16',20:'ENH MC,SPRITE,RGB,YUV COLOR 1,ENH SPR',22:'RECORD FAIL ID + PHOTO + BOARD/CORE',23:'RESET BEFORE LOADING OTHER SOFTWARE'}
    screen=''.join(rows.get(y,'').ljust(40) for y in range(25))
    b.data.append('summary_screen:')
    codes=bytes(ord(c)&63 if '@'<=c<='Z' else ord(c) for c in screen)
    for p in range(0,1000,40): b.data.append('.byte '+','.join(map(str,codes[p:p+40])))
    source=(ROOT/'src/runtime.asm').read_text()+'\n'+'\n'.join(b.code+b.data)+'\n'
    (build/'bench-generated.asm').write_text(source)
    origin,code,symbols=assemble(build/'bench-generated.asm',ROOT)
    if origin+len(code)>=0xc000: raise ValueError(f'Program overlaps results: ${origin+len(code):04x}')
    if len(b.cases)>251: raise ValueError('Result buffer exceeded')
    # Temporary DRAM data must never replace the currently executing case.
    for case in b.cases:
        if 'temporary_dram_page' in case:
            lo,hi=case['temporary_dram_page'],case['temporary_dram_page']+256
            a,z=symbols[f'case_{case["id"]}'],symbols[f'case_{case["id"]}_done']
            if a<hi and z>lo: raise ValueError(f'DRAM page overlaps case {case["id"]}')
    prg=origin.to_bytes(2,'little')+code
    (build/'kawari-test.prg').write_bytes(prg)
    (build/'kawari-test.d64').write_bytes(disk_image(prg))
    (build/'symbols.json').write_text(json.dumps(symbols,indent=2)+'\n')
    manifest={'format':1,'firmware':'1.20','cases':b.cases,'prg_sha256':hashlib.sha256(prg).hexdigest(),'load':origin,'end':origin+len(code),'case_count':len(b.cases),'visuals':['80-column attributes','640 cell bitmap','320x200x16','640x200x4','160x200x16','enhanced multicolor','sprite overlay','RGB palette pattern','YUV palette change (text mode)','enhanced sprites','enhanced sprites over 320x200x16']}
    (build/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    table=['# Native case list','', 'Generated by `tools/build.py`. IDs below are hexadecimal, matching the C64 summary. Full diagnostics are in the native result buffer and VICE JSON.','', '| ID | Feature | Check | Required capability |','|---|---|---|---|']
    table += [f'| {c["id"]:02X} | {c["feature"]} | {c["name"]} | {c["gate"] or "extensions"} |' for c in b.cases]
    (ROOT/'docs/CASES.md').write_text('\n'.join(table)+'\n')
    (build/'symbols.vs').write_text('\n'.join(f'al C:{v:04x} .{k}' for k,v in symbols.items() if isinstance(v,int) and 0x0800<=v<0xc000)+'\n')
    print(f'{len(b.cases)} cases, {len(prg)} bytes, end=${origin+len(code):04x}, SHA256={manifest["prg_sha256"]}')


if __name__=='__main__': main()
