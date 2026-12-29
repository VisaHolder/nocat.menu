#!/bin/sh
# Builds nocat.menu with MinGW-w64 g++ (MSYS2). Everything it needs is in this folder.
#   sh build.sh            JOBS=4 sh build.sh   four files at a time
# The result is build/release: copy its "mods" folder into the game's.
cd "$(dirname "$0")" || exit 1
B=${BUILD:-build}; O=$B/obj; R=$B/release
command -v g++ >/dev/null || PATH=/mingw64/bin:/c/msys64/mingw64/bin:$PATH
command -v g++ >/dev/null || { echo "g++ not found. Install MSYS2, then in its terminal: pacman -S mingw-w64-x86_64-gcc"; exit 1; }
mkdir -p "$O" "$R/mods/nocat" "$R/licenses" || exit 1
F="-std=c++17 -O2 -fpermissive -w -D_CRT_SECURE_NO_WARNINGS -DNOCAT_SEH -include nocat/seh.h -Isdk/vicehook/inc -Isrc -Inocat -Iported
 -Icarview/ingame -Icarview/renderer/src -Icarview/renderer/third_party -Icarview/parts/cpp -Icarview/parts/cpp/third_party -Icarview/paint/cpp -DCARVIEW_WITH_PAINT"
F=$(echo $F)  # on one line
export F O
if [ ! -f "$O/libViceHook.a" ]; then  # made inside that folder, because dlltool writes its scratch files where it runs
  cp sdk/vicehook/ViceHook.def "$O/" && (cd "$O" && dlltool -d ViceHook.def -D ViceHook.dll -l new.a && mv new.a libViceHook.a) || exit 1
fi
# what every file is checked against: the newest header, table or included file
H=$(ls -t src/*.h src/*.inc src/builds/*.h nocat/*.h nocat/*.inl nocat/*.inc ported/*.h ported/*.inl ported/*.inc include/*.h sdk/vicehook/inc/*.h $(find carview -type f ! -path 'carview/ingame/*.cpp') | head -1)
SRC="src/*.cpp nocat/*.cpp ported/*.cpp carview/ingame/*.cpp"
for f in $SRC; do
  o=$O/$(basename "$f" .cpp).o
  { [ -f "$o" ] && [ "$o" -nt "$f" ] && [ "$o" -nt "$H" ]; } || echo "$f"
done | xargs -r -P "${JOBS:-$(nproc)}" -I{} sh -c '
  b=$(basename {} .cpp); echo {}
  g++ $F -c {} -o "$O/$b.o" 2> "$O/$b.err" || { echo "FAILED {}"; grep error "$O/$b.err" | head -5; exit 1; }' || exit 1
set --
for f in $SRC; do set -- "$@" "$O/$(basename "$f" .cpp).o"; done
g++ -shared -static -s -o "$R/mods/nocat.asi" "$@" "$O/libViceHook.a" -luser32 -lgdi32 -lwinhttp -lbcrypt -lwindowscodecs -lole32 -loleaut32 -lshell32 -lshlwapi -luuid -ladvapi32 -lcomdlg32 -lversion -lwinmm -lhid -lpsapi -lsetupapi -ldbghelp -lpropsys || exit 1
cp -r data/* "$R/mods/nocat/" && cp LICENSE "$R/LICENSE.txt" && cp -r licenses/* "$R/licenses/" &&
  cp sdk/vicehook/LICENSE "$R/licenses/ViceHook-LICENSE.txt" && cp sdk/vicehook/NOTICE.md "$R/licenses/ViceHook-NOTICE.md" || exit 1
echo "Built $R/mods/nocat.asi"
