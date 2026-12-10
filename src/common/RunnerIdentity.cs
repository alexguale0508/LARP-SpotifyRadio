using System;
using System.Diagnostics;
using System.IO;

internal static class RunnerIdentity {
    static bool KnownName(string name) {
        return Array.Exists(new[]{"larp.exe","vodka.exe","game_scarlett_master.exe"},
            known => String.Equals(name, known, StringComparison.OrdinalIgnoreCase));
    }

    internal static bool IsRunner(string executable) {
        if (KnownName(Path.GetFileName(executable))) return true;
        try {
            var version = FileVersionInfo.GetVersionInfo(executable);
            return KnownName(version.OriginalFilename);
        } catch (IOException) { return false; }
          catch (UnauthorizedAccessException) { return false; }
    }

    internal static bool HasRunner(string directory) {
        if (File.Exists(Path.Combine(directory, "larp.exe"))) return true;
        if (!Directory.Exists(directory)) return false;
        try {
            foreach (string executable in Directory.EnumerateFiles(directory, "*.exe"))
                if (IsRunner(executable)) return true;
        } catch (IOException) {}
          catch (UnauthorizedAccessException) {}
        return false;
    }
}
