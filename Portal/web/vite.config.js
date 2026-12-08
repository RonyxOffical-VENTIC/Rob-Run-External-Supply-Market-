import { defineConfig } from 'vite';
import react from '@vitejs/plugin-react';

// Dev: `npm run dev:server` (API on :8080) + `npm run dev:web` (this, with /api proxied).
const API = 'http://127.0.0.1:8080';

export default defineConfig({
  plugins: [react()],
  server: {
    port: 3000,
    proxy: { '/api': API, '/dl': API, '/config.js': API },
  },
  build: { outDir: 'dist', emptyOutDir: true },
});
