# The launcher page calls these methods by name.
-keepclassmembers class tv.cove.** { @android.webkit.JavascriptInterface <methods>; }
-keepclasseswithmembers,includedescriptorclasses class tv.cove.** { native <methods>; }
