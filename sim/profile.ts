// O perfil da placa: lido do mesmo boards/<placa>/board.h que o firmware usa, para o simulador ser a placa.
import { existsSync, readFileSync } from "node:fs";
import { join, resolve } from "node:path";

const firmware = resolve(import.meta.dir, "../firmware");

export function boardProfile(name: string) {
  const file = join(firmware, "boards", name, "board.h");
  if (!existsSync(file)) throw new Error(`placa desconhecida: ${name} (as pastas de firmware/boards)`);
  const src = readFileSync(file, "utf8");
  const def = (key: string) => src.match(new RegExp(`#define BOARD_${key}\\s+(.+?)\\s*(//.*)?$`, "m"))?.[1];
  const num = (key: string) => Number(def(key) ?? "-1");
  return {
    name,
    title: JSON.parse(def("TITLE") ?? `"${name}"`) as string,
    touch: true,
    plus: num("BTN_PLUS") >= 0,
    pwr: num("BTN_PWR") >= 0 && num("PWR_USABLE") === 1,
    w: num("LCD_W"),
    h: num("LCD_H"),
  };
}
