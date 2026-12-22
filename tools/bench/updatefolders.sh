# updatefolders.sh: the launcher against folders as players make them (GitHub issues 28 and 31): one package extracted over the other, the other region's update, no PARAM.SFO, a decrypted EBOOT.BIN, an encrypted EBOOT,
# an Asian disc, discs K2XPC does not know .. Windowless; the files are hard links to the player's own, whose sums are compared before and after. Pictures: build/runs/folders/shots/NAME
cd "$(dirname "$0")/../.."; R="$PWD/build/runs/folders"; [ -e "$R" ] && { echo "$R is there already"; exit 1; }; mkdir -p "$R/shots"; EU="$PWD/../BCES00081"; US="$PWD/../BCUS98116"; UD="$PWD/../Killzone 2 BCUS98116/PS3_GAME"; ED="$PWD/../Killzone 2  BCES00081/PS3_GAME"
sums() { md5sum "$EU/PARAM.SFO" "$US/PARAM.SFO" "$EU/USRDIR/"EBOOT.* "$US/USRDIR/"EBOOT.* "$UD/PARAM.SFO" "$ED/PARAM.SFO"; }; sums > "$R/before.md5"
sfo() { python - "$1" "$2" "$3" "$4" <<'P'
import sys,struct; d=bytearray(open(sys.argv[1],'rb').read()); k,v,n=struct.unpack('<3I',d[8:20])
for i in range(n):
    a,f,l,m,o=struct.unpack('<HHIII',d[20+i*16:36+i*16]); key=d[k+a:d.index(b'\0',k+a)].decode(); w={'TITLE_ID':sys.argv[3],'APP_VER':sys.argv[4]}.get(key)
    if w: d[v+o:v+o+len(w)]=w.encode()
open(sys.argv[2],'wb').write(d)
P
}
case_() { I="$R/$1"; D="$I/UPDATE AND GAME DATA HERE"; mkdir -p "$D" "$I/game"; cp build/pkg/K2XPC.exe "$I/"; }
disc() { mkdir -p "$D/$3/PS3_GAME/USRDIR"; cp "$1/ICON0.PNG" "$D/$3/PS3_GAME/"; sfo "$1/PARAM.SFO" "$D/$3/PS3_GAME/PARAM.SFO" "$2" 01.00; ln "$1/USRDIR/data_ps3.psarc" "$D/$3/PS3_GAME/USRDIR/"; } # FROM ID FOLDER
eb() { mkdir -p "$D/$2/USRDIR"; ln "$1/USRDIR/$3" "$D/$2/USRDIR/$4"; }; dat() { mkdir -p "$D/$2/USRDIR"; ln "$1/USRDIR/added_data_ps3.psarc" "$D/$2/USRDIR/"; cp -rl "$1/USRDIR/patch_data_ps3" "$D/$2/USRDIR/"; }; pap() { mkdir -p "$D/$1"; sfo "$US/PARAM.SFO" "$D/$1/PARAM.SFO" "$2" "$3"; }
case_ a_good_apart;   disc "$UD" BCUS98116 Game; eb "$US" "Update 1.29" EBOOT.elf EBOOT.elf; pap "Update 1.29" BCUS98116 01.29; dat "$US" "Update 1.28"; pap "Update 1.28" BCUS98116 01.28
case_ b_says_128;     disc "$UD" BCUS98116 Game; eb "$US" "Update 1.29" EBOOT.elf EBOOT.elf; eb "$US" "Update 1.29" EBOOT.BIN EBOOT.BIN; dat "$US" "Update 1.29"; pap "Update 1.29" BCUS98116 01.28; dat "$US" "Update 1.28"; pap "Update 1.28" BCUS98116 01.28
case_ c_other_region; disc "$UD" BCUS98116 .; eb "$EU" "Update 1.29" EBOOT.elf EBOOT.elf; pap "Update 1.29" BCES00081 01.29; dat "$US" "Update 1.28"; pap "Update 1.28" BCUS98116 01.28
case_ d_no_papers;    disc "$UD" BCUS98116 Game; eb "$US" u129 EBOOT.elf EBOOT.elf; dat "$US" u128
case_ e_elf_as_bin;   disc "$UD" BCUS98116 Game; eb "$US" Update EBOOT.elf EBOOT.BIN; dat "$US" Update; pap Update BCUS98116 01.29
case_ f_encrypted;    disc "$UD" BCUS98116 Game; eb "$US" "Update 1.29" EBOOT.BIN EBOOT.BIN; pap "Update 1.29" BCUS98116 01.29; dat "$US" "Update 1.28"; pap "Update 1.28" BCUS98116 01.28
case_ g_128_twice;    disc "$UD" BCUS98116 Game; eb "$US" "Update 1.29" EBOOT.BIN EBOOT.BIN; dat "$US" "Update 1.29"; pap "Update 1.29" BCUS98116 01.28; dat "$US" "Update 1.28"; pap "Update 1.28" BCUS98116 01.28
case_ h_asia;         disc "$UD" BCAS20066 "Killzone 2 (Asia)"; eb "$US" "Update 1.29" EBOOT.elf EBOOT.elf; pap "Update 1.29" BCAS20066 01.29; dat "$US" "Update 1.28"; pap "Update 1.28" BCAS20066 01.28
case_ i_no_data;      disc "$ED" BCES00081 Game; eb "$EU" "Update 1.29" EBOOT.elf EBOOT.elf; pap "Update 1.29" BCES00081 01.29
case_ j_no_update;    disc "$ED" BCES00081 Game
case_ k_other_game;   disc "$ED" BCES00081 Game; eb "$US" "Some game" EBOOT.BIN EBOOT.BIN; pap "Some game" BLES01234 01.29
case_ l_asia_mixed;   disc "$UD" BCAS20066 Game; eb "$US" "Update 1.29" EBOOT.elf EBOOT.elf; pap "Update 1.29" BCAS20066 01.29; dat "$US" "Update 1.28"; pap "Update 1.28" BCUS98116 01.28 # the USA's data is not taken
case_ m_asia_one;     disc "$UD" BCAS20066 Game; eb "$US" BCAS20066.1.29 EBOOT.elf EBOOT.elf; dat "$US" BCAS20066.1.29; pap BCAS20066.1.29 BCAS20066 01.29 # as in issue 52
case_ n_unknown;      disc "$UD" BCXX00001 Game; eb "$US" Update EBOOT.elf EBOOT.elf; dat "$US" Update; pap Update BCXX00001 01.29
case_ o_unknown_none; disc "$UD" BCXX00001 Game; eb "$EU" "Update 1.29" EBOOT.elf EBOOT.elf; pap "Update 1.29" BCES00081 01.29
case_ p_unknown_code; disc "$UD" BCXX00001 Game; dat "$US" Update; pap Update BCXX00001 01.29; python - "$US/USRDIR/EBOOT.elf" "$D/Update/USRDIR/EBOOT.elf" <<'P'
import sys; d=bytearray(open(sys.argv[1],'rb').read()); d[0x100000]^=1; open(sys.argv[2],'wb').write(d) # a copy with other code
P
for d in "$R"/[a-p]_*; do n=$(basename "$d"); (KZ_NO_UPDATE=1 KZ_LAUNCHER_SHOTS="$(cygpath -w "$R/shots/$n")" KZ_LAUNCHER_KEYS="13:esc" timeout 40 "$d/K2XPC.exe" > "$d/out.txt" 2>&1) & done; wait
for d in "$R"/[a-p]_*; do echo "== $(basename "$d")"; grep -a "launcher:" "$d/out.txt" | sed 's/.*UPDATE AND GAME DATA HERE//' | cut -c1-160; grep -a -o 'combined in .*' "$d/out.txt"; f=$(ls -d "$d/userdata/update/"*/ 2>/dev/null); [ -n "$f" ] && python - "$f" <<'P'
import sys,struct,os; p=sys.argv[1]; d=open(p+'PARAM.SFO','rb').read(); k,v,n=struct.unpack('<3I',d[8:20]); print('   put together:',{d[k+a:d.index(b'\0',k+a)].decode():d[v+o:v+o+l].split(b'\0')[0].decode() for a,f,l,m,o in (struct.unpack('<HHIII',d[20+i*16:36+i*16]) for i in range(n)) if d[k+a:d.index(b'\0',k+a)] in (b'TITLE_ID',b'APP_VER')},os.path.basename(p[:-1]),'EBOOT.elf',os.path.getsize(p+'USRDIR/EBOOT.elf'),'patches',len(os.listdir(p+'USRDIR/patch_data_ps3')))
P
done; sums | diff - "$R/before.md5" && echo "the player's own files are unchanged"
