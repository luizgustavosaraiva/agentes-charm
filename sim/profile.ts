// O perfil da placa: lido do mesmo boards/<placa>/board.h que o firmware usa, para o simulador ser a placa. Os perfis
// de teste (telas de placas que ainda não chegaram) ficam em sim/perfis/<nome>.h, no mesmo formato.
import { existsSync, readFileSync } from "node:fs";
import { join, resolve } from "node:path";

const firmware = resolve(import.meta.dir, "../firmware");
const tests = resolve(import.meta.dir, "perfis");

export function boardProfile(name: string) {
  const board = join(firmware, "boards", name, "board.h");
  const test = join(tests, `${name}.h`);
  const file = existsSync(board) ? board : existsSync(test) ? test : "";
  if (!file) throw new Error(`placa desconhecida: ${name} (as pastas de firmware/boards ou os perfis de sim/perfis)`);
  const src = readFileSync(file, "utf8");
  const def = (key: string) => src.match(new RegExp(`#define BOARD_${key}\\s+(.+?)\\s*(//.*)?$`, "m"))?.[1];
  const num = (key: string, fallback = -1) => Number(def(key) ?? fallback);
  return {
    name,
    title: JSON.parse(def("TITLE") ?? `"${name}"`) as string,
    test: file === test,  // um perfil de teste: não há placa (nem firmware) com este nome
    touch: true,
    plus: num("BTN_PLUS") >= 0,
    pwr: num("BTN_PWR") >= 0 && num("PWR_USABLE") === 1,
    imu: num("IMU_ADDR") >= 0,  // o acelerômetro (os gestos)
    w: num("LCD_W"),
    h: num("LCD_H"),
    round: num("LCD_ROUND", 0) === 1,
    oled: num("LCD_OLED", 0) === 1,
    widthUm: num("LCD_WIDTH_UM", 27720),
  };
}
