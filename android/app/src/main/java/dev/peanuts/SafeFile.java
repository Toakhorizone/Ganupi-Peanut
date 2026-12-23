package dev.peanuts;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;

/** A small file replaced whole: written beside itself, on the storage, then renamed over the old one. The battery that dies or the app that is closed in the middle leaves the old file or the
 *  new one, never half of either */
public final class SafeFile {
    private SafeFile() {}

    public static void write(File to, byte[] bytes) throws IOException {
        File tmp = new File(to.getPath() + ".tmp");
        try {
            try (FileOutputStream out = new FileOutputStream(tmp)) {
                out.write(bytes);
                out.getFD().sync();
            }
            Files.move(tmp.toPath(), to.toPath(), StandardCopyOption.REPLACE_EXISTING);
        } catch (IOException | RuntimeException e) {
            tmp.delete();
            throw e;
        }
    }
}
