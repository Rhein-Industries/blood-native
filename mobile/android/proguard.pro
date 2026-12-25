# host/jni.c finds these by name.
-keep class blood.host.NativeProgram { native <methods>; }
-keep interface blood.host.Screen { *; }
-keep class blood.host.Trap { <init>(java.lang.String); }
-keep class blood.host.AppView { public static void tellAll(java.lang.String, byte[]); }
# Android makes it again by its name.
-keep class blood.host.Helper { <init>(); }
