// Modalis - laedt das Plugin auf macOS so wie Bitwig: als "Bundle" ueber
// CoreFoundation (nicht direkt per dlopen). Findet Fehler in Info.plist,
// Signatur oder Bundle-Aufbau.
#include <CoreFoundation/CoreFoundation.h>
#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  CFURLRef url = CFURLCreateFromFileSystemRepresentation(
      kCFAllocatorDefault, reinterpret_cast<const UInt8*>(argv[1]), std::strlen(argv[1]), true);
  CFBundleRef bundle = CFBundleCreate(kCFAllocatorDefault, url);
  if (!bundle) { std::printf("FEHLER: Bundle nicht erkannt\n"); return 1; }
  CFErrorRef err = nullptr;
  if (!CFBundleLoadExecutableAndReturnError(bundle, &err)) {
    CFStringRef desc = err ? CFErrorCopyDescription(err) : nullptr;
    char buf[1024] = "?";
    if (desc) CFStringGetCString(desc, buf, sizeof(buf), kCFStringEncodingUTF8);
    std::printf("FEHLER beim Laden: %s\n", buf);
    if (err) { CFStringRef d = CFCopyDescription(err); CFStringGetCString(d, buf, sizeof(buf), kCFStringEncodingUTF8); std::printf("%s\n", buf); }
    return 1;
  }
  void* entry = CFBundleGetDataPointerForName(bundle, CFSTR("clap_entry"));
  std::printf("Bundle geladen, clap_entry %s\n", entry ? "gefunden" : "FEHLT");
  return entry ? 0 : 1;
}
