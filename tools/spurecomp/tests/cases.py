"""Expected values worked out by hand from the SPU ISA v1.2 text, not produced by running anything.
Each case: instruction, operands (ra, rb, rc, rt as four words; one word means all four), imm, expected rt."""
C = []
def t(name, exp, ra='0', rb='0', rc='0', rt='0', imm=0): C.append((name, ra, rb, rc, rt, imm, exp))

# --- constants
t('il', 'ffff8000', imm=0x8000)
t('il', '00007fff', imm=0x7fff)
t('ilh', '80018001', imm=0x8001)
t('ilhu', '80010000', imm=0x8001)
t('iohl', '1234ffff', rt='12340f0f', imm=0xf0f0)
t('ila', '0003ffff', imm=0x3ffff)
t('fsmbi', 'ff0000ff 00000000 ffffffff 000000ff', imm=0x90f1)
# --- add, subtract, carry, borrow
t('a', '80000000 00000000 ffffffff 00000003', '7fffffff ffffffff 80000000 1', '1 1 7fffffff 2')
t('ai', '7fffffff ffffffff 00000000 fffffe01', '80000000 0 1 fffffe02', imm=-1)
t('ah', '80000000 0001ffff 0000fffe 12345678', '7fffffff ffff8000 8000ffff 12345678', '00010001 00027fff 8000ffff 0')
t('ahi', '7fff0000 fffffffe ffffffff ffffffff', '80000001 0000ffff 0 0', imm=-1)
t('sf', '00000001 ffffffff 80000000 7fffffff', '1 1 80000000 80000001', '2 0 0 0')   # rb - ra
t('sfi', '00000200 fffffe00 00000000 00000001', 'fffffe00 200 0 ffffffff', imm=0)
t('sfi', 'fffffe00 fffffdff 00000000 7ffffe00', '0 1 fffffe00 80000000', imm=-512)
t('sfh', '0001ffff 80000000 00000001 ffff0000', '00010001 80000000 ffffffff 00010000', '00020000 0 ffff0000 0')
t('sfhi', 'ffff0000 80000000 fff60005 ffffffff', '00010000 80000000 000afffb 00010001', imm=0)
t('cg', '00000001 00000000 00000001 00000000', 'ffffffff fffffffe 80000000 0', '1 1 80000000 0')
t('bg', '00000001 00000000 00000001 00000001', '1 2 0 ffffffff', '1 1 0 ffffffff')    # 1 = no borrow
t('addx', '00000000 ffffffff 00000004 80000000', 'ffffffff ffffffff 1 7fffffff', '0 0 2 0', rt='1 fffffffe 3 ffffffff')
t('sfx', '00000000 ffffffff 00000001 00000004', '1 1 1 1', '1 1 3 5', rt='1 0 0 1')
t('cgx', '00000001 00000000 00000001 00000000', 'ffffffff ffffffff ffffffff 0', '0 0 ffffffff ffffffff', rt='1 0 1 0')
t('bgx', '00000001 00000000 00000001 00000000', '5 5 4 6', '5 5 5 5', rt='1 0 0 1')
# --- multiply
t('mpy', '00000001 c0008000 40000000 ffff8001', 'ffff 7fff 8000 ffff', 'ffff 8000 8000 7fff')
t('mpyu', 'fffe0001 3fff8000 40000000 00000000', 'abcdffff 7fff 8000 ffff0000', 'ffff 8000 8000 ffffffff')
t('mpyi', 'fffffffe 00000000 00008000 00000001', '2 0 ffff8000 ffff', imm=-1)
t('mpyui', '0001fffe 00000000 7fff8000 fffe0001', '2 0 8000 ffff', imm=-1)            # immediate becomes ffff
t('mpya', '00000000 80000000 00000007 00000000', 'ffff 7fff 2 0', '1 1 3 5', '1 7fff8001 1 0')
t('mpyh', '00010000 fffe0000 00000000 56780000', '00010000 0002ffff 0000ffff 00015678', '1 ffff ffff 5678')
t('mpys', '00000000 ffffc000 00004000 ffffffff', 'ffff 7fff 8000 ffff', 'ffff 8000 8000 1')
H1, H2 = 'ffff0000 7fff1111 80002222 0000ffff', 'ffff0000 80003333 80004444 00017777'
t('mpyhh', '00000001 c0008000 40000000 00000000', H1, H2)
t('mpyhhu', 'fffe0001 3fff8000 40000000 00000000', H1, H2)
t('mpyhha', '00000002 c0008001 00000000 00000005', H1, H2, rt='1 1 c0000000 5')
t('mpyhhau', '00000000 3fff8001 80000000 00000005', H1, H2, rt='1ffff 1 40000000 5')
# --- count, average, sum, sign extension
t('clz', '00000020 00000000 0000001f 00000007', '0 80000000 1 01ffffff')
t('clz', '00000001 00000008 00000000 00000010', '7fffffff 00ffffff ffffffff 0000ffff')
t('cntb', '00080104 00000000 08080808 01020304', '00ff010f 0 ffffffff 8003070f')
t('avgb', '01010080 ff800101 00000000 02020202', '01000000 ff000102 0 01010101', '000100ff ffff0100 0 02020202')
t('absdb', 'ff010000 01fe0180 00000000 0a0a0a0a', '00010203 ff010080 0 0a0a0a0a', 'ff000203 feff0100 0 0')
t('sumb', '03fc0006 00000000 000403fc 00010001', '00010203 0 ffffffff 00000100', 'ffffffff 0 01010101 01000000')
t('xsbh', 'ff80007f 0000ffff 00010000 ffffff80', '1280347f ab00cdff 00010000 00ff0080')
t('xshw', 'ffff8000 00007fff ffffffff 00000000', '12348000 ffff7fff ffff 12340000')
t('xswd', 'ffffffff 80000000 00000000 7fffffff', '12345678 80000000 ffffffff 7fffffff')
# --- logic
A, B = 'ff00ff00 0f0f0f0f 00000000 ffffffff', '0ff00ff0 ffffffff 00000000 12345678'
t('and', '0f000f00 0f0f0f0f 00000000 12345678', A, B)
t('or', 'fff0fff0 ffffffff 00000000 ffffffff', A, B)
t('xor', 'f0f0f0f0 f0f0f0f0 00000000 edcba987', A, B)
t('nand', 'f0fff0ff f0f0f0f0 ffffffff edcba987', A, B)
t('nor', '000f000f 00000000 ffffffff 00000000', A, B)
t('eqv', '0f0f0f0f 0f0f0f0f ffffffff 12345678', A, B)
t('andc', 'f000f000 00000000 00000000 edcba987', A, B)
t('orc', 'ff0fff0f 0f0f0f0f ffffffff ffffffff', A, B)
t('andi', 'ff00fe00 0f0f0e0f 00000000 fffffe0f', A, imm=-497)                         # fffffe0f
t('andhi', 'fe00fe00 0e0f0e0f 00000000 fe0ffe0f', A, imm=-497)
t('andbi', '0f000f00 0f0f0f0f 00000000 0f0f0f0f', A, imm=0x0f)
t('andbi', '80800000 00000080 00000000 80808080', 'ff807f00 00010281 0 ffffffff', imm=-384)  # only the low 8 bits: 80
t('ori', 'fffffe01 fffffe0f fffffe00 ffffffff', '1 f 0 ffffffff', imm=-512)
t('orhi', 'fe00fe01 fe00fe0f fe00fe00 ffffffff', '1 f 0 ffffffff', imm=-512)
t('orbi', '80808081 8080808f 80808080 ffffffff', '1 f 0 ffffffff', imm=-128)
t('xori', 'fffffffe fffffff0 ffffffff 00000000', '1 f 0 ffffffff', imm=-1)
t('xorhi', 'fffffffe fffffff0 ffffffff 00000000', '1 f 0 ffffffff', imm=-1)
t('xorbi', '7f7f7f7e 7f7f7f70 7f7f7f7f 80808080', '1 f 0 ffffffff', imm=127)
t('orx', '8421ffff 00000000 00000000 00000000', '80000000 04000000 00200000 0001ffff')
t('selb', 'f0f0f0f0 12345678 9abcdef0 1a3c5e70', '0 12345678 12345678 12345678', 'ffffffff 9abcdef0 9abcdef0 9abcdef0',
  'f0f0f0f0 0 ffffffff 0f0f0f0f')
# --- word shifts: 6-bit counts, 32..63 give zero (or sign)
t('shl', '80000000 00000000 00000000 00000002', '1 ffffffff ffffffff 1', '1f 20 3f 41')
t('shli', '00000000 00000000 00000000 00000000', '1 2 ffffffff 80000000', imm=32)
t('shli', '80000000 00000000 80000000 00000000', '1 2 ffffffff 80000000', imm=31)
t('rotm', '00000001 00000000 ffffffff 00000000', '80000000 ffffffff ffffffff ffffffff', 'ffffffe1 ffffffe0 0 1')
t('rotmi', '00000001 00000000 00000001 00000000', '80000000 7fffffff ffffffff 1', imm=-31)
t('rotmi', '00000000 00000000 00000000 00000000', '80000000 7fffffff ffffffff 1', imm=-32)
t('rotma', 'ffffffff ffffffff 80000000 00000000', '80000000 80000000 80000000 7fffffff', 'ffffffe1 ffffffe0 0 1')
t('rotmai', 'ffffffff 00000000 ffffffff 00000000', '80000000 7fffffff ffffffff 1', imm=-32)
t('rotmai', 'f8000000 07ffffff ffffffff 00000000', '80000000 7fffffff ffffffff 1', imm=-4)
t('rot', '00000003 80000001 80000001 40000000', '80000001 80000001 80000001 80000000', '1 20 0 3f')
t('roti', '23456781 00000000 ffffffff 00000010', '12345678 0 ffffffff 1', imm=4)
# --- halfword shifts: 5-bit counts, 16..31 give zero (or sign)
t('shlh', '80000000 00020004 ffff0000 00010000', '00010001 00010001 ffffffff 00010001', '000f0010 00010002 0000001f 00200011')
t('shlhi', '80008000 00000000 00000000 80000000', '00010003 00020000 0 ffff0000', imm=15)
t('shlhi', '00000000 00000000 00000000 00000000', '00010003 00020000 0 ffff0000', imm=16)
t('rothm', '00010000 ffff7fff 00000001 00008000', '80008000 ffffffff ffffffff 80008000', 'fff1fff0 0000ffff 00010011 00010000')
t('rothmi', '00010000 00010000 00010001 00000000', '80007fff 80000001 ffffffff 0', imm=-15)
t('rothmi', '00000000 00000000 00000000 00000000', '80007fff 80000001 ffffffff 0', imm=-16)
t('rotmah', 'ffffffff ffffffff 80000000 ffff0000', '80008000 80008000 80007fff 80007fff', 'fff1fff0 00010011 00000001 00010001')
t('rotmahi', 'ffff0000 ffff0000 ffffffff 00000000', '80007fff 80000001 ffffffff 0', imm=-16)
t('rotmahi', 'f80007ff f8000000 ffffffff 00000000', '80007fff 80000001 ffffffff 0', imm=-4)
t('roth', '00030001 80018001 23416ac5 00000000', '80018000 80018001 1234c56a 0', '00010001 00100000 00040008 0')
t('rothi', '23416785 00100000 ffffffff 00000080', '12345678 00010000 ffffffff 8', imm=4)
# --- quadword shifts and rotates
Q = '00112233 44556677 8899aabb ccddeeff'
Q1 = '00001122 33445566 778899aa bbccddee'                                            # Q shifted right one byte
t('rotqby', '33445566 778899aa bbccddee ff001122', Q, '3 0 0 0')
t('rotqby', 'ff001122 33445566 778899aa bbccddee', Q, 'ffffffff 0 0 0')
t('rotqbyi', '11223344 55667788 99aabbcc ddeeff00', Q, imm=17)
t('rotqbyi', Q, Q, imm=-16)
t('rotqbybi', '22334455 66778899 aabbccdd eeff0011', Q, '17 0 0 0')                   # 23 bits: 2 bytes
t('shlqby', 'ff000000 00000000 00000000 00000000', Q, 'f 0 0 0')
t('shlqby', '0', Q, '10 0 0 0')
t('shlqby', Q, Q, '20 0 0 0')
t('shlqbyi', '8899aabb ccddeeff 00000000 00000000', Q, imm=8)
t('shlqbyi', '0', Q, imm=31)
t('shlqbybi', '11223344 55667788 99aabbcc ddeeff00', Q, 'f 0 0 0')
t('shlqbybi', '0', Q, '80 0 0 0')
t('rotqmby', '00000000 00112233 44556677 8899aabb', Q, 'fffffffc 0 0 0')
t('rotqmby', '0', Q, 'fffffff0 0 0 0')
t('rotqmby', Q, Q, '0')
t('rotqmbyi', Q1, Q, imm=-1)
t('rotqmbyi', '0', Q, imm=-16)
t('rotqmbybi', Q1, Q, 'fffffff8 0 0 0')                                               # (0 - 31) & 31 = 1
t('rotqmbybi', Q1, Q, 'fffffffc 0 0 0')                                               # bits 24..28 are still 31
t('rotqmbybi', '00000011 22334455 66778899 aabbccdd', Q, 'fffffff0 0 0 0')
t('rotqbi', '00000000 00000000 00000000 00000003', '80000000 0 0 1', '9 0 0 0')       # 9 & 7 = 1
t('rotqbii', '00000000 00000000 00000000 000000c0', '80000000 0 0 1', imm=7)
t('rotqbii', '00000000 00000001 80000000 00000000', '0 1 80000000 0', imm=0)
t('shlqbi', '00000000 00000001 00000000 00000002', '80000000 0 80000000 1', '1 0 0 0')
t('shlqbii', '0000007f ffffff80 00000000 00000080', '0 ffffffff 0 1', imm=7)
t('rotqmbi', '40000000 00000000 40000000 00000000', '80000000 0 80000000 1', 'ffffffff 0 0 0')
t('rotqmbii', '01000000 00000000 02000000 00000000', '80000000 1 0 1', imm=-7)
# --- insertion masks, shuffle, gather, form mask
t('cbd', '10111213 14151603 18191a1b 1c1d1e1f', '5 0 0 0', imm=2)
t('chd', '10111213 14150203 18191a1b 1c1d1e1f', '5 0 0 0', imm=2)
t('cwd', '10111213 00010203 18191a1b 1c1d1e1f', '5 0 0 0', imm=2)
t('cdd', '00010203 04050607 18191a1b 1c1d1e1f', '5 0 0 0', imm=2)
t('cbx', '10111213 14151617 18191a1b 1c1d1e03', 'fffffffe 0 0 0', '11 0 0 0')
t('chx', '10111213 14151617 18191a1b 1c1d0203', 'fffffffe 0 0 0', '11 0 0 0')
t('cwx', '10111213 14151617 18191a1b 00010203', 'fffffffe 0 0 0', '11 0 0 0')
t('cdx', '10111213 14151617 00010203 04050607', 'fffffffe 0 0 0', '11 0 0 0')
t('shufb', '00ffa0af 0000ffff 808000a0 11225566', Q, 'a0a1a2a3 a4a5a6a7 a8a9aaab acadaeaf',
  '000f101f 80bfc0df e0ff6070 01020506')
t('gb', '0000000a 00000000 00000000 00000000', '1 2 ffffffff 0')
t('gbh', '00000085 00000000 00000000 00000000', '00010000 00000000 00000001 00020003')
t('gbb', '00008811 00000000 00000000 00000000', '01020204 01fe0000 00000001 00000203')
t('fsm', 'ffffffff 00000000 ffffffff 00000000', 'fffffffa 0 0 0')
t('fsmh', 'ffff0000 00000000 00000000 0000ffff', '181 0 0 0')
t('fsmb', 'ff0000ff 00000000 ffffffff 000000ff', 'ffff90f1 0 0 0')
# --- integer compares
t('ceq', 'ffffffff 00000000 ffffffff 00000000', '1 1 0 80000000', '1 2 0 0')
t('ceqh', 'ffff0000 0000ffff ffffffff 00000000', '00010001 00020003 0 80008000', '00010002 00010003 0 0')
t('ceqb', 'ff00ff00 ffffffff 000000ff 00000000', '01020304 0 010203ff ffffffff', '01000300 0 000000ff 0')
t('cgt', '00000000 ffffffff 00000000 ffffffff', 'ffffffff 0 5 7fffffff', '0 ffffffff 5 80000000')
t('clgt', 'ffffffff 00000000 00000000 00000000', 'ffffffff 0 5 7fffffff', '0 ffffffff 5 80000000')
t('cgth', '0000ffff 00000000 ffff0000 00000000', 'ffff0001 00050005 7fff8000 0', '00000000 00050005 80007fff 0')
t('clgth', 'ffff0000 00000000 0000ffff 00000000', 'ffff0000 00050005 7fff8000 0', '00000001 00050005 80007fff 0')
t('cgtb', '00ffff00 00000000 00000000 ff00ff00', 'ff017f80 0 05050505 01ff01ff', '00ff807f 0 05050505 0')
t('clgtb', 'ff0000ff 00000000 00000000 ffffffff', 'ff017f80 0 05050505 01ff01ff', '00ff807f 0 05050505 0')
t('ceqi', 'ffffffff 00000000 00000000 ffffffff', 'fffffe00 200 0 fffffe00', imm=-512)
t('ceqhi', 'ffff0000 00000000 ffffffff 00000000', 'fe000200 0 fe00fe00 00000100', imm=-512)
t('ceqbi', 'ff000000 00000000 000000ff 00ff0000', '80000001 0 7f7f7f80 00800000', imm=-128)
t('cgti', '00000000 ffffffff ffffffff 00000000', 'fffffe00 fffffe01 7fffffff 80000000', imm=-512)
t('cgthi', '0000ffff ffffffff ffff0000 00000000', 'fe00fe01 7fff0000 00018000 fdfffdff', imm=-512)
t('cgtbi', '00ffffff ffffffff 00000000 ffffffff', '8081007f 0 80808080 ffffffff', imm=-128)
t('clgti', '00000000 ffffffff 00000000 00000000', 'fffffe00 fffffe01 7fffffff 80000000', imm=-512)
t('clgthi', '0000ffff 00000000 00000000 ffffffff', 'fe00fe01 7fff0000 00018000 ffffffff', imm=-512)
t('clgtbi', '00ff0000 00000000 00000000 ffffffff', '8081007f 0 80808080 ffffffff', imm=-128)
# --- single precision. 7fffffff is the largest number; 7f800000 = 2^128 is an ordinary number.
t('fa', '40400000 7f800000 7fffffff 00000000', '3f800000 7f000000 7fffffff 3f800000', '40000000 7f000000 7fffffff bf800000')
# 1+2^-25 truncates to 1; -1+2^-27 truncates toward zero; -0 + -0 = +0; denormals are zero
t('fa', '3f800000 bf7fffff 00000000 00000000', '3f800000 bf800000 80000000 00400000', '33000000 32000000 80000000 00400000')
t('fa', '7fffffff ff000000 ffffffff 7f7fffff', '7fffffff ff800000 ffffffff 7f7fffff', '00800000 7f000000 ff000000 00800000')
t('fs', 'bf800000 00000000 7f800000 ffffffff', '3f800000 7fc00000 7f800000 ffffffff', '40000000 7fc00000 00000000 7fffffff')
# 1-2^-27 truncates down; -2^-149 underflows to +0; 2^127-2^128; -0 - 0 = +0
t('fs', '3f7fffff 00000000 ff000000 00000000', '3f800000 00800000 7f000000 80000000', '32000000 00800001 7f800000 00000000')
t('fm', '40c00000 00000000 00000000 00000000', '40000000 bf800000 7fffffff 00400000', '40400000 00000000 00000000 7f000000')
# 2^127*2 = 2^128; 2^127*4 and -2^128*4 saturate; 2^128*2^-126 = 4
t('fm', '7f800000 7fffffff ffffffff 40800000', '7f000000 7f000000 ff800000 7f800000', '40000000 40800000 40800000 00800000')
# (1+2^-23)^2 truncates to 1+2^-22; +-2^-127 underflows to +0
t('fm', '3f800002 00000000 00000000 00800000', '3f800001 00800000 80800000 00800000', '3f800001 3f000000 3f000000 3f800000')
# fused: (1+2^-23)^2 - (1+2^-22) = 2^-46
t('fma', '40e00000 28800000 7fffffff 00000000', '40000000 3f800001 7f800000 3f800000', '40400000 3f800001 40000000 3f800000',
  '3f800000 bf800002 7f800000 bf800000')
# 2^129 - 2^128 with an out-of-range product; max*0 + -0 = +0; 2^128 - max = -(2^128 - 2^105)
t('fma', '7f800000 00000000 ff7ffffe 00000000', '7f800000 7fffffff 7f800000 0', '40000000 00000000 3f800000 0',
  'ff800000 80000000 ffffffff 80000000')
t('fms', '40a00000 00000000 7f800000 00000000', '40000000 3f800000 7f800000 0', '40400000 3f800000 40000000 0',
  '3f800000 3f800000 7f800000 0')
t('fnms', 'c0a00000 00000000 ff800000 3f800000', '40000000 3f800000 7f800000 7fffffff', '40400000 3f800000 40000000 00000000',
  '3f800000 3f800000 7f800000 3f800000')
t('fceq', 'ffffffff ffffffff ffffffff 00000000', '0 00400000 7fc00001 7fc00001', '80000000 80000001 7fc00001 7fc00002')
t('fcmeq', 'ffffffff ffffffff ffffffff 00000000', 'bf800000 807fffff ffc00001 7f800000', '3f800000 00000000 7fc00001 7f800001')
t('fcgt', 'ffffffff 00000000 ffffffff 00000000', '7fffffff 007fffff 3f800000 bf800000', '7f800000 80000000 bf800000 3f800000')
t('fcgt', 'ffffffff ffffffff 00000000 ffffffff', 'ff800000 00800000 ffffffff 00000000', 'ffc00000 007fffff ff800000 80800000')
t('fcmgt', 'ffffffff 00000000 ffffffff 00000000', 'ff800001 80000000 80800000 bf800000', '7f800000 00000001 007fffff 3f800000')
t('cflts', '7fffffff 80000000 ffffffff 00000000', '4f000000 cf000000 bfffffff bf7fffff', imm=173)
t('cflts', '7fffffff 80000000 7fffffff 80000000', '7fc00000 ffc00000 7f800000 ff800000', imm=173)
t('cflts', '00010000 ffff0000 00008000 7fffffff', '3f800000 bf800000 3f000000 47000000', imm=157)   # * 2^16
t('cfltu', 'ffffffff 80000000 00000000 ffffff00', '4f800000 4f000000 bf800000 4f7fffff', imm=173)
t('cfltu', 'ffffffff 00000000 ffffffff 00000001', '7fc00000 ffc00000 7f800000 3fffffff', imm=173)
t('cfltu', '00010000 00000000 00008000 80000000', '3f800000 bf800000 3f000000 47000000', imm=157)
t('csflt', '4effffff cf000000 bf800000 00000000', '7fffffff 80000000 ffffffff 0', imm=155)
t('csflt', '3f800000 bf800000 37800000 00000000', '10000 ffff0000 1 0', imm=139)                    # / 2^16
t('csflt', '0f7fffff 00000000 8f800000 00800000', '7fffffff 1 80000000 2', imm=28)                  # / 2^127
t('cuflt', '4f7fffff 4f000000 3f800000 00000000', 'ffffffff 80000000 1 0', imm=155)
t('cuflt', '4b800000 4b800001 3f800000 4b7fffff', '1000001 1000003 1 ffffff', imm=155)              # truncates above 2^24
# frest/frsqest: zero, underflow and denormal inputs are fixed by the ISA. Accuracy is tested in semantics.cpp.
t('frest', '7fffffff ffffffff 00000000 7fffffff', '0 80000000 7e800000 007fffff')
t('frsqest', '7fffffff 7fffffff 7fffffff 7fffffff', '0 80000000 007fffff 807fffff')
# base 1.0, step 512/8192 = 2^-4, Y = 2^18/2^19 = 1/2: 1 - 2^-5 = 0.96875
t('fi', '3f800000 bf780000 3ffffc00 00000000', '0 00040000 0 0', '3f800000 bf800200 3ffffc00 000003ff')
# --- double precision (two slots)
t('dfa', '40080000 00000000 7ff00000 00000000', '3ff00000 0 7fefffff ffffffff', '40000000 0 7fefffff ffffffff')
t('dfa', '3ff00000 00000000 7ff80000 00000000', '3ff00000 0 7ff00000 0', '3ca00000 0 fff00000 0')   # tie to even; inf-inf
t('dfs', 'bff00000 00000000 00000000 00000000', '3ff00000 0 3ff00000 0', '40000000 0 3ff00000 0')
t('dfm', '40180000 00000000 00000000 00000000', '40000000 0 00000000 1', '40080000 0 7fe00000 0')   # denormal input is zero
t('dfm', '00080000 00000000 7ff80000 00000000', '00100000 0 7ff80000 5', '3fe00000 0 3ff00000 0')   # denormal result kept
D1 = '3ff00000 0 bff00000 0'
t('dfma', '401c0000 00000000 bff00000 00000000', '40000000 0 0 0', '40080000 0 0 0', rt=D1)
t('dfms', '40140000 00000000 3ff00000 00000000', '40000000 0 0 0', '40080000 0 0 0', rt=D1)
t('dfnms', 'c0140000 00000000 bff00000 00000000', '40000000 0 0 0', '40080000 0 0 0', rt=D1)
t('dfnma', 'c01c0000 00000000 7ff80000 00000000', '40000000 0 7ff00000 0', '40080000 0 0 0', rt=D1)
t('fesd', '3ff00000 00000000 00000000 00000000', '3f800000 12345678 00000001 ffffffff')
t('fesd', 'c7efffff e0000000 7ff00000 00000000', 'ff7fffff 0 7f800000 0')
t('frds', '3f800000 00000000 7f800000 00000000', '3ff00000 00000000 7fefffff ffffffff')
t('frds', '3f800000 00000000 3f800002 00000000', '3ff00000 10000000 3ff00000 30000000')             # ties to even
t('dfcgt', 'ffffffff ffffffff 00000000 00000000', '40000000 0 7ff80000 0', '3ff00000 0 0 0')
t('dfceq', 'ffffffff ffffffff 00000000 00000000', '80000000 0 7ff80000 0', '0 0 7ff80000 0')
t('dfcmgt', 'ffffffff ffffffff 00000000 00000000', 'c0000000 0 3ff00000 0', '3ff00000 0 bff00000 0')
t('dfcmeq', 'ffffffff ffffffff 00000000 00000000', 'bff00000 0 7ff80000 0', '3ff00000 0 7ff80000 0')

def words(s):
    w = [int(x, 16) for x in s.split()]
    if len(w) == 1: return tuple(w * 4)
    assert len(w) == 4, s
    return tuple(w)
