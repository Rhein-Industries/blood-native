# host/jni.c finds these by name.
-keep class blood.host.NativeProgram { native <methods>; }
-keep interface blood.host.Screen { *; }
-keep class blood.host.Trap { <init>(java.lang.String); }
