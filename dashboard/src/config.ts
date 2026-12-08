/** True in the build published on the web (vercel.json), false in the one the gateway serves itself. */
export const CLOUD = import.meta.env.VITE_CLOUD === "1";
