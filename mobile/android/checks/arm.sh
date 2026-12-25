#!/bin/sh
# Builds the library of this folder for arm64 and has Android 9's own runtime load it and run its apps, on a Linux
# computer without a device: arm/OnArt.java. It needs what is named here and has to be root, for chroot:
#   ANDROID_NDK_HOME  the NDK, r27 or newer
#   ANDROID_JAR       the android.jar of any platform from 28 on
#   R8_JAR            https://dl.google.com/android/maven2/com/android/tools/r8/8.5.35/r8-8.5.35.jar
#   ANDROID_ROOT      a folder with system/{bin,lib64,framework,etc,usr} out of the system.img of
#                     https://dl.google.com/android/repository/sys-img/android/arm64-v8a-28_r02.zip; `debugfs -R "rdump ..."`
#                     takes them out of the first partition, which starts at sector 2048
# and qemu-aarch64-static, python3 and a JDK.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$ANDROID_ROOT out=$here/target/arm to=$ANDROID_ROOT/data/blood
rm -rf "$out/classes" "$to"
mkdir -p "$out/classes" "$to" "$root/proc" "$root/dev/socket" "$root/vendor" "$root/data/dalvik-cache/arm64"
(cd "$here/../../.." && env -u BLOOD_CC blood build mobile/android/checks --target aarch64-unknown-linux-android28 --emit cdylib -o "$to/libchecks.so")

java=$here/../java/blood/host
# Not the view, which needs the main thread of a real app.
javac -nowarn --release 11 -cp "$ANDROID_JAR" -d "$out/classes" "$java/Events.java" "$java/Screen.java" "$java/Program.java" \
    "$java/Trap.java" "$java/NativeProgram.java" "$java/Wire.java" "$here"/arm/*.java
java -cp "$R8_JAR" com.android.tools.r8.D8 --min-api 28 --lib "$ANDROID_JAR" --output "$to/app.zip" "$out"/classes/blood/host/*.class

[ -e "$root/dev/urandom" ] || mknod -m 666 "$root/dev/urandom" c 1 9
[ -e "$root/dev/null" ] || mknod -m 666 "$root/dev/null" c 1 3
cp "$(command -v qemu-aarch64-static)" "$root/qemu"
# What Android's logd would get.
python3 "$here/arm/logd.py" "$root/dev/socket/logdw" > "$out/log.txt" &
logd=$!
mount -t proc proc "$root/proc"
trap 'kill $logd; umount "$root/proc"' EXIT
sleep 1
chroot "$root" /qemu -E ANDROID_ROOT=/system -E ANDROID_DATA=/data /system/bin/dalvikvm64 -cp /data/blood/app.zip \
    blood.host.OnArt /data/blood/libchecks.so /data/blood/w
sleep 1
grep -q '^I blood: said é😀$' "$out/log.txt"
grep -q '^W blood: warned$' "$out/log.txt"
echo "ok: the log"
