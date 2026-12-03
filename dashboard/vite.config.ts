import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";

export default defineConfig({
  plugins: [react()],
  build: { assetsDir: "assets", sourcemap: false },
  server: {
    host: "127.0.0.1",
    // Development only: reach the gateway through an SSH tunnel. The Host header is kept so the
    // gateway's same-origin check still applies.
    proxy: { "/api": { target: "http://127.0.0.1:8080", changeOrigin: false } },
  },
});
