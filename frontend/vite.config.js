import { defineConfig } from 'vite';
import fs from 'fs';
import path from 'path';
import { fileURLToPath } from 'url';

const __dirname = path.dirname(fileURLToPath(import.meta.url));

export default defineConfig({
  plugins: [
    {
      name: 'update-version',
      apply: 'build',
      buildStart() {
        // version.json живёт в data/config (источник истины для LittleFS),
        // а не в frontend/public — data/ здесь не генерируется с нуля.
        const versionPath = path.resolve(__dirname, '..', 'data', 'config', 'version.json');
        let config;
        try {
          const raw = fs.readFileSync(versionPath, 'utf-8');
          config = JSON.parse(raw);
        } catch {
          config = {};
        }
        const now = new Date();
        const pad = (n) => String(n).padStart(2, '0');
        const dateStr =
          pad(now.getDate()) + '.' +
          pad(now.getMonth() + 1) + '.' +
          now.getFullYear() + '.' +
          pad(now.getHours()) + '.' +
          pad(now.getMinutes());
        config.version = dateStr;
        fs.writeFileSync(versionPath, JSON.stringify(config, null, 2), 'utf-8');
        console.log(`✅ version.json обновлён: ${dateStr}`);
      }
    }
  ],
  build: {
    outDir: '../data',
    // false, чтобы сборка frontend не удаляла data/config/*.json
    emptyOutDir: false,
    rollupOptions: {
      output: {
        entryFileNames: 'bundle.js',
        assetFileNames: 'style.css',
        manualChunks: undefined,
      }
    }
  },
  server: {
    proxy: {
      '/api': {
        target: 'http://192.168.4.1',
        changeOrigin: true,
      }
    }
  }
});
