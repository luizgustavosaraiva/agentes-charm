// agentes-charm, etapa 5: a conversa. A tela mostra um agente de cada vez; a fala vai direto para a DM da pessoa
// com o agente escolhido, e a resposta volta falada, numa tela só dela: o rosto e o nome de quem respondeu, o texto
// em páginas e a fala. Cada agente tem o seu estado (trabalhando, a frase do que faz, trabalho em segundo plano),
// e uma resposta de um agente que ficou para trás nunca aparece no rosto de outro.
//
// Rosto: segure BOOT para falar (até 30 s) e solte para enviar.
//        PLUS (toque) ou passar o dedo para o lado troca de agente; PLUS segurado abre os Ajustes.
//        PWR (toque) apaga ou acende a tela; PWR segurado por 3 s desliga (também em Ajustes > Desligar agora).
// Resposta: fica na tela até PWR; tocar, PLUS ou passar o dedo para a esquerda avança a página, para a direita
//           volta; BOOT responde a quem falou.
// Ajustes: PLUS vai para o próximo item, BOOT entra no item, PWR salva e sai.
//          Em "Wi-Fi", BOOT abre o modo de configuração (rede própria + QR code).
//          Dentro do item: PLUS aumenta, BOOT diminui, PWR confirma.
#include <math.h>
#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <string.h>

#include "agent.h"
#include "cJSON.h"
#include "app.h"
#include "app_ui.h"
#include "avisos.h"
#include "config.h"
#include "sound.h"
#include "board_info.h"
#include "ota.h"
#include "sys.h"
#include "timers.h"
#include "buttons.h"
#include "display.h"
#include "os.h"
#include <time.h>
#include "face.h"
#include "focus.h"
#include "places.h"
#include "gestures.h"
#include "launcher.h"
#include "kv.h"
#include "link.h"
#include "motion.h"
#include "mural.h"
#include "portal.h"
#include "reminders.h"
#include "screen.h"
#include "server.h"
#include "power.h"
#include "settings.h"
#include "sticker.h"
#include "touch.h"
#include "update.h"
#include "ui.h"
#include "ui_apps.h"
#include "ui_call.h"
#include "call.h"
#include "capture.h"
#include "rec.h"
#include "wifi.h"

static const char *TAG = "gadget";

#define MAX_SECONDS 30
#define CHUNK (AUDIO_RATE / 50)  // 20 ms
#define LONG_PRESS_MS 800
#define CLICK_MS 80  // corta o clique do botão no começo e no fim da gravação
#define MIN_TALK_MS 400
#define PWR_HOLD_MS 3000  // segurar PWR por 3 s desliga
#define REPLY_QUEUE 4

// O que o Charm faz agora (o que cada agente faz fica em `states`).
typedef enum { MOOD_IDLE, MOOD_LISTEN, MOOD_SENDING, MOOD_NOTE } mood_t;
static bool listen_touch;  // a fala de agora é pelo dedo na tela

// O que se sabe de cada agente da lista, pela posição.
typedef struct {
  bool busy;        // pensando ou escrevendo agora
  bool typing;
  char line[160];   // a frase do que faz ("Navegando na web", "Vou abrir o Mercado Livre…")
  bool work_live;   // trabalho em segundo plano (ADR 0121 do agentes.chat)
  char work[96];
  int64_t work_next;  // quando vem o próximo update (ms do relógio interno), 0: sem data
  bool done;          // terminou um trabalho que a pessoa ainda não leu (ponto verde)
} agent_state_t;

uint16_t *fb;
static int16_t *rec;
static bool screen_on = true;
int64_t last_activity;
#define DIZZY_MS 2500
static int64_t dizzy_until;  // chacoalhado: tonto até aqui (na tela principal)
BIG_STATIC static agent_t agents[LINK_MAX_AGENTS];
BIG_STATIC static agent_state_t states[LINK_MAX_AGENTS];
static int agent_count, current;
static mood_t mood = MOOD_IDLE;
static char note[220];  // legenda passageira (MOOD_NOTE)
static bool note_warn;
static int64_t note_until;

// A tela de resposta aberta e as que esperam a vez.
static bool reply_open;
BIG_STATIC static link_event_t reply_now;
static agent_t reply_agent;
bool has_touch;
#define CLOCK_HOLD_MS 1500  // segurar o dedo no relógio abre os Ajustes
#define TALK_HOLD_MS 450    // segurar o dedo no agente fala (se ligado nos Ajustes)
static int home_hold_ms(void);
static int reply_page, reply_pages;
static bool reply_follow;  // as páginas acompanham a fala até a pessoa navegar
static int64_t reply_since;
BIG_STATIC static link_event_t reply_queue[REPLY_QUEUE];
static int reply_queued;

// Antes de conhecer os agentes: o braço direito com a cara padrão dele.
const agent_t PLACEHOLDER = {.name = "agentes.chat", .color = "teal", .eyes = "round", .accessory = "headset"};

int64_t now_ms(void) { return os_us() / 1000; }
static void reminder_event(const link_reminder_t *m);
static void reminder_screen(const char *id, bool ringing);
int64_t wall_now(void);
static void tz_online(void);
static bool reminders_report(void);

static void power_latch(bool on) {
  // A trava (GPIO2 na Waveshare, GPIO3 na muma) segura o caminho da bateria: sem ela a placa desliga fora do USB.
  sys_power_latch(on);
}

static bool anyone_busy(void) {
  for (int i = 0; i < agent_count; i++)
    if (states[i].busy) return true;
  return false;
}

// ---- Pedidos que esperam a pessoa (aprovar uma ação, criar um agente ou uma equipe) ----
// Chegam do servidor (LINK_DECISION) e ficam numa lista até serem decididos aqui ou no app. A tela abre por cima da
// principal; PWR fecha sem decidir (o pedido segue esperando, e tocar no agente abre de novo).
#define DECISIONS 4
typedef struct {
  char id[40], agent[40], title[200], yes[24], no[24];
  char *detail;
  link_decision_t x;  // os campos de decisions2 (zerado num servidor antigo: decidir sim ou não, sem mais nada)
  int pages;          // as páginas do `body` na tela
  int page, seen;     // a página aberta e a última que a pessoa já viu (o aceitar espera a última)
  int selected;       // a opção realçada
  int step;           // respostas rápidas: a pergunta na tela (== x.step_count: a conferência)
  int picks[LINK_DEC_STEPS];  // ... e o que foi escolhido em cada uma (-1: ainda não)
} decision_t;
BIG_STATIC static decision_t decisions[DECISIONS];
static int decision_count;
static int dec_open = -1;  // qual está na tela
static char dec_status[96];
static bool dec_warn;
static int64_t dec_sent_at;  // esperando o servidor confirmar
static char dec_held[40];    // o pedido que chegou com uma tela de agente aberta: abre quando ela fechar

// ---- Encontrar dispositivo ----
// O app (Dispositivos › ⋯ › Encontrar dispositivo) manda o Charm tocar alto até a pessoa achá-lo (na mochila, numa
// gaveta). A tela diz por quê e como parar, e o som passa por cima do volume dos Ajustes só enquanto procura. Para com
// o toque, qualquer botão, o Parar do app ou sozinho depois de FIND_MAX_S (dito na tela).
#define FIND_MAX_S 120
typedef enum { FIND_TOUCH, FIND_BUTTON, FIND_TIMEOUT, FIND_APP } find_end_t;
static bool finding;
static int64_t find_until;
static char find_who[40];
static bool find_was_off;              // a tela estava apagada: ao parar sem ninguém por perto, apaga de novo
static const char *find_unreported;  // como parou sem conexão: o app fica sabendo quando ela voltar
static void show_find(void);
static void find_start(const char *who, int seconds);
static void find_stop(find_end_t by);

static int decision_of_agent(int agent) {
  if (agent < 0 || agent >= agent_count) return -1;
  for (int i = 0; i < decision_count; i++)
    if (strcmp(decisions[i].agent, agents[agent].id) == 0) return i;
  return -1;
}

// Com o relógio acertado (depois de 2025), o pedido que passou do prazo (`expiresAt`) já não vale.
static bool decision_expired(const decision_t *d) {
  time_t now = time(NULL);
  return d->x.expires_at && now > 1735689600 && d->x.expires_at <= now;
}

static void decision_remove(int i) {
  free(decisions[i].detail);
  memmove(decisions + i, decisions + i + 1, (decision_count - i - 1) * sizeof(decision_t));
  decision_count--;
  if (dec_open == i) dec_open = -1;
  else if (dec_open > i) dec_open--;
}

// A ligação: o servidor atende ligações e há com quem falar (a tela principal mostra o "Ligar").
static bool call_available(void) { return link_online() && link_server_has("call") && agent_count > 0; }

static const char *caption(char *buf, size_t size, bool *warn) {
  *warn = false;
  if (mood == MOOD_NOTE) {
    *warn = note_warn;
    return note;
  }
  if (reminders_missed() >= 0) {  // é do Charm, não da conexão: aparece com ou sem rede
    *warn = true;
    return "Lembrete perdido · toque para ver";
  }
  if (!server_paired()) return "Conecte ao agentes.chat nos Ajustes";
  wifi_status_t w = wifi_status();
  if (w.state == WIFI_NO_NETWORKS) {
    *warn = true;
    return "Sem rede salva · Ajustes > Wi-Fi";
  }
  if (w.state != WIFI_CONNECTED) {
    *warn = true;
    if (w.why[0]) snprintf(buf, size, "%s · reconectando", w.why);
    else snprintf(buf, size, "Procurando Wi-Fi…");
    return buf;
  }
  if (!link_online()) {
    // Nunca só "Conectando…" para sempre: depois de alguns segundos, diz o que houve (e segue tentando).
    const char *why = link_last_error();
    if (link_waiting_ms() > 8000 && why[0]) {
      *warn = true;
      snprintf(buf, size, "%s · tentando de novo", why);
      return buf;
    }
    return "Conectando…";
  }
  if (mood == MOOD_LISTEN)
    return listen_touch    ? "Ouvindo · solte envia · deslize p/ baixo cancela"
           : board()->plus ? "Ouvindo · solte envia · PLUS cancela"
                            : "Ouvindo · solte envia · toque cancela";
  if (mood == MOOD_SENDING) return "Enviando…";
  if (!agent_count) return "";
  if (decision_of_agent(current) >= 0 && !focus_active()) {  // em foco o pedido espera, sem chamar
    *warn = true;
    return "Precisa de você · toque para ver";
  }
  const agent_state_t *st = &states[current];
  if (st->done) return "Respondeu · toque para ler";
  if (agent_count && agents[current].no_ai[0] && !st->busy) {
    *warn = true;  // falar com ele não daria em nada: diz por quê antes
    return agents[current].no_ai;
  }
  if (st->line[0]) return st->line;
  if (st->busy) return st->typing ? "Escrevendo…" : "Pensando…";
  if (st->work_live) {
    int64_t left = st->work_next ? (st->work_next - now_ms()) / 60000 : -1;
    if (left > 0) snprintf(buf, size, "Em segundo plano · update em ~%d min", (int)left);
    else snprintf(buf, size, "Em segundo plano: %s", st->work);
    return buf;
  }
  const char *quiet = avisos_caption(buf, size);  // em foco, a tela diz desde quando e o que espera
  if (quiet) return quiet;
  // Com ligação, a legenda ensina os dois jeitos do BOOT (o botão verde tem a palavra "Ligar" embaixo).
  return call_available() ? "Segure BOOT p/ falar · 2× p/ ligar" : "Segure BOOT para falar";
}

static int64_t anim_start;  // o relógio das animações
static float listen_level;  // 0..1, a voz enquanto grava

static float anim_t(void) { return (now_ms() - anim_start) / 1000.0f; }
static void update_status(void);

// Bateria fraca (20% ou menos, fora do USB): a animação anda mais devagar e o agente para de flutuar.
static bool battery_low(void) {
  power_t p = power_get();
  return p.battery && !p.usb && p.percent <= 20;
}

// As transições só com a tela acesa e fora da bateria fraca: apagada não há o que ver, e na bateria fraca cada
// quadro a mais gasta o que a animação já economiza.
static void motion_policy(void) { motion_allow(screen_on && !battery_low()); }

// O acelerômetro só mede quando há o que ver: todos os gestos com a tela acesa; com ela apagada, só o que acende, e
// só se a pessoa ligou "Acender ao pegar" (senão o sensor dorme).
static void gestures_policy(void) {
  gestures_need(screen_on ? GESTURES_ALL : settings.lift_wake ? GESTURES_LIFT : GESTURES_OFF);
}

static void home_pose(agent_pose_t *out) {
  const agent_state_t *st = agent_count ? &states[current] : NULL;
  bool working = mood == MOOD_SENDING || (st && st->busy);
  agent_pose_t pose = {0};
  agent_idle_pose(anim_t(), (float)current, working, &pose);
  pose.depth = 1;  // na tela principal, em camadas
  if (battery_low()) pose.lift = 0;
  if (mood == MOOD_LISTEN) {  // ouvindo: olhos bem abertos, o corpo pulsa com a voz
    pose.eyes = "wide";
    pose.expression = NULL;
    pose.blink = false;
    pose.turn_x = pose.turn_y = 0;
    pose.squash = -listen_level * 1.2f;
    pose.lift = 0;  // ouvindo, fica no chão: quem se mexe é a voz
    pose.active = false;
  } else if (now_ms() < dizzy_until) {  // chacoalhado: olhos em espiral, a cabeça girando
    float t = anim_t();
    pose.expression = "dizzy";
    pose.blink = false;
    pose.turn_x = cosf(t * 6) * 0.8f, pose.turn_y = sinf(t * 6) * 0.4f;
  } else if (working) {
    pose.look_x = 0.04f, pose.look_y = -0.05f;  // olhando para cima, pensando
    if (st && st->typing) pose.writing = true;
  } else if (st && st->done) {
    pose.expression = "star";  // terminou e há o que ler: olhos de estrela, junto da legenda verde
  }
  *out = pose;
}

// Mais de uma página no `body` e a última ainda sem ver: só se pode recusar, ou ler.
static bool decision_locked(const decision_t *d) {
  return d->x.mode == LINK_DEC_DECIDE && d->seen < d->pages - 1;
}

static void decision_view(const decision_t *d, const agent_t *who, ui_decision_t *v) {
  *v = (ui_decision_t){.who = who, .title = d->title, .detail = d->detail, .yes = d->yes, .no = d->no, .x = &d->x,
                       .page = d->page, .selected = d->selected, .locked = decision_locked(d),
                       .status = dec_status, .warn = dec_warn};
}

// Uma resposta rápida: várias perguntas de escolha, respondidas uma depois da outra e mandadas juntas no fim.
static bool is_quick(const decision_t *d) { return d->x.step_count > 0; }

static void quick_view(const decision_t *d, const agent_t *who, ui_quick_t *q) {
  *q = (ui_quick_t){.who = who, .title = d->title, .x = &d->x, .step = d->step, .picks = d->picks,
                    .selected = d->selected, .status = dec_status, .warn = dec_warn};
}

// Diz no registro que um pedido abriu na tela (as respostas rápidas com o número de perguntas).
static void decision_opened(int i) {
  const decision_t *d = &decisions[i];
  if (is_quick(d)) LOGI(TAG, "respostas rápidas: %s (%d perguntas)", d->title, d->x.step_count);
}

static void show_decision(void) {
  if (finding) return show_find();  // quem procura o Charm vem antes de tudo
  const decision_t *d = &decisions[dec_open];
  int i = link_agent_index(d->agent);
  update_status();
  if (is_quick(d)) {
    ui_quick_t q;
    quick_view(d, i >= 0 ? &agents[i] : &PLACEHOLDER, &q);
    ui_draw_quick(fb, &q);
    present(fb);
    return;
  }
  ui_decision_t v;
  decision_view(d, i >= 0 ? &agents[i] : &PLACEHOLDER, &v);
  ui_draw_decision(fb, &v);
  present(fb);
}

// Os nomes da data, por extenso e curtos (o Relógio e a tela principal com relógio).
static const char *const DAYS[] = {"domingo", "segunda", "terça", "quarta", "quinta", "sexta", "sábado"};
static const char *const DAYS_SHORT[] = {"dom", "seg", "ter", "qua", "qui", "sex", "sáb"};
static const char *const MONTHS[] = {"janeiro", "fevereiro", "março",    "abril",   "maio",     "junho",
                                     "julho",   "agosto",    "setembro", "outubro", "novembro", "dezembro"};
static const char *const MONTHS_SHORT[] = {"jan", "fev", "mar", "abr", "mai", "jun",
                                           "jul", "ago", "set", "out", "nov", "dez"};

// O que a tela principal com relógio mostra agora (Ajustes › Tela principal): a hora e a data no fuso do servidor (ou
// por que não há hora) e os próximos lembretes que esperam a hora. Com o agente grande, só diz isso à tela.
static void home_info_update(void) {
  BIG_STATIC static ui_home_info_t info;  // ~700 bytes: na PSRAM, como a cópia da tela
  memset(&info, 0, sizeof info);
  info.on = settings.home_info;
  if (info.on) {
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    if (tm.tm_year + 1900 >= 2025) {
      strftime(info.clock, sizeof info.clock, "%H:%M", &tm);
      snprintf(info.date, sizeof info.date, "%s, %d de %s", DAYS[tm.tm_wday], tm.tm_mday, MONTHS[tm.tm_mon]);
      snprintf(info.date_short, sizeof info.date_short, "%s, %d %s", DAYS_SHORT[tm.tm_wday], tm.tm_mday,
               MONTHS_SHORT[tm.tm_mon]);
    } else {
      info.clock_warn = wifi_status().state != WIFI_CONNECTED;
      strlcpy(info.clock_why, info.clock_warn ? "Sem hora certa · conecte o Wi-Fi" : "Acertando a hora pela internet…",
              sizeof info.clock_why);
    }
    int64_t wall = wall_now();
    for (int i = 0; i < reminders_count() && info.reminder_count < UI_HOME_REMINDERS; i++) {
      const reminder_t *r = reminders_at(i);
      if (r->state != REM_WAITING) continue;  // o perdido aparece na legenda; o já visto, em nenhum lugar
      int n = info.reminder_count++;
      reminder_label(r, wall, info.reminders[n].when, sizeof info.reminders[n].when);
      strlcpy(info.reminders[n].text, r->text, sizeof info.reminders[n].text);
    }
  }
  ui_set_home_info(&info);
}

// A tela principal no quadro (sem mandar ao painel).
static void draw_home(void) {
  agent_pose_t pose;
  home_pose(&pose);
  const agent_t *a = agent_count ? &agents[current] : &PLACEHOLDER;
  uint8_t marks[LINK_MAX_AGENTS] = {0};
  for (int i = 0; i < agent_count; i++)
    marks[i] = states[i].busy || states[i].work_live ? 1 : states[i].done ? 2 : 0;
  char buf[160];
  bool warn;
  const char *text = caption(buf, sizeof buf, &warn);
  update_status();
  home_info_update();
  ui_set_home_call(call_available());
  ui_draw_home(fb, a, current, agent_count, marks, &pose, text, warn);
}

static bool call_on;  // a tela da ligação está aberta: ela desenha sozinha (o resto só guarda o estado)

static void show_home(void) {
  if (call_on || mural_showing()) return;  // a tela de cima desenha sozinha; esta volta quando ela fechar
  if (finding) return show_find();
  if (dec_open >= 0) return show_decision();  // o pedido fica por cima da tela principal até ser fechado
  draw_home();
  present(fb);
}

// A tela principal de novo, já à vista (a hora, a bateria, a legenda): ao painel vai só o retângulo que mudou.
static void refresh_home(void) {
  draw_home();
  flush_changed(0, screen()->h);
}

// O rosto pequeno da tela de resposta: a vida de quem fala, e tonto de quem não conseguiu responder.
static void reply_face_pose(agent_pose_t *pose) {
  *pose = (agent_pose_t){0};
  agent_idle_pose(anim_t(), 1, false, pose);
  if (reply_now.failed) pose->expression = "dizzy";
  if (audio_playing()) {  // falando: o rosto alterna feliz e aberto no ritmo das sílabas
    pose->expression = ((int)(anim_t() * 5)) % 2 ? "happy" : NULL;
    pose->squash = sinf(anim_t() * 9) * 0.5f;
  }
}

static bool reply_is_sticker(void) { return sticker_known(reply_now.sticker); }

static void show_reply(void) {
  if (call_on || mural_showing()) return;
  if (finding) return show_find();
  if (reply_is_sticker()) {  // a figurinha ocupa a tela; embaixo, quem mandou e o que acompanha
    const char *hint = board()->pwr ? "PWR sai" : "Deslize p/ baixo sai";
    ui_draw_sticker(fb, &reply_agent, reply_now.sticker, anim_t(), reply_now.reply.text, hint);
    reply_pages = 1;
    present(fb);
    return;
  }
  agent_pose_t face;
  reply_face_pose(&face);
  const char *sub = reply_now.failed    ? reply_now.text
                    : reply_now.history ? "Última conversa"
                    : reply_now.ask     ? "Precisa de você"
                                        : "Respondeu";
  bool app = reply_now.ask || reply_now.failed;  // o que resolve está no app
  const char *hint = board()->pwr ? (app ? "Resolva no app · PWR sai" : "Toque avança · PWR sai")
                                   : (app ? "Resolva no app · deslize p/ baixo sai" : "Toque avança · deslize p/ baixo sai");
  reply_pages = ui_draw_reply(fb, &reply_agent, &face, sub, app, reply_now.reply.text, reply_page, hint);
  present(fb);
}

void redraw(void) {
  if (reply_open) show_reply();
  else show_home();
}

static void set_mood(mood_t m) {
  mood = m;
  if (!reply_open) show_home();
}

static void update_flow(bool from_app);
static char update_failed[96];  // o motivo de uma atualização pedida pelo app, enviado ao reconectar

// Firmware novo em teste: confirmado ao conectar ao servidor; sem conexão em TRIAL_MS, volta ao anterior.
#define TRIAL_MS (3 * 60 * 1000)
static bool on_trial;


static void trial_confirm(void) {
  if (!on_trial) return;
  on_trial = false;
  ota_mark_good();
  LOGI(TAG, "firmware novo confirmado: falou com o servidor");
  char line[64];
  snprintf(line, sizeof line, "Atualizado para a %s", CHARM_FIRMWARE);
  show_note(line, false, 3000);
}

static void trial_tick(void) {
  if (!on_trial || now_ms() < TRIAL_MS) return;
  // Não falou com o servidor: pode ser o firmware. Volta ao que funcionava (a tela do próximo boot diz qual).
  LOGW(TAG, "firmware novo não conectou ao servidor em %d min: voltando ao anterior", TRIAL_MS / 60000);
  show_note("Esta versão não conectou ao servidor · voltando à anterior", true, 3000);
  os_delay_ms(3000);
  ota_mark_bad_and_reboot();
  on_trial = false;  // sem versão anterior para voltar: fica nesta
}

void show_note(const char *text, bool warn, int ms) {
  strlcpy(note, text, sizeof note);
  note_warn = warn;
  note_until = now_ms() + ms;
  set_mood(MOOD_NOTE);
}

// A lista mudou: o estado de cada agente acompanha o id dele.
static void refresh_agents(void) {
  BIG_STATIC static agent_t old[LINK_MAX_AGENTS];  // fora da pilha: são alguns KB
  BIG_STATIC static agent_state_t was[LINK_MAX_AGENTS];
  int n = agent_count;
  memcpy(old, agents, sizeof old);
  memcpy(was, states, sizeof was);
  agent_count = link_agents(agents, LINK_MAX_AGENTS);
  memset(states, 0, sizeof states);
  for (int i = 0; i < agent_count; i++)
    for (int j = 0; j < n; j++)
      if (strcmp(agents[i].id, old[j].id) == 0) states[i] = was[j];
  current = agent_count ? link_selected() : 0;
}

// ---- Energia do chip (como no Hermes Gadget SDK) ----
// O processador fica entre 80 e 240 MHz (sobe só para desenhar, gravar ou tocar). Na bateria, com a tela apagada e
// sem conversa, o chip cochila (light sleep): o Wi-Fi acorda a cada poucos beacons para receber o servidor, e
// qualquer botão acorda na hora. Os pinos da trava de energia, da tela, do amplificador e do I2C ficam presos.
static bool pm_ok, dozing, talking_now;

static void pm_init(void) { pm_ok = sys_pm_init(); }

static void fast(bool on) { sys_fast(on); }

// Rádio: nenhuma economia durante a conversa (gravar, enviar, tocar a resposta); a escolhida nos Ajustes com a tela
// acesa; a máxima (acorda a cada ~300 ms) cochilando. Na ligação, por fase: sem economia só com a fala da pessoa
// subindo (o turno aberto) e com a do agente descendo e tocando; ouvindo o silêncio e pensando, a mínima (o rádio
// dorme entre os beacons, e o que chega espera no máximo um intervalo deles).
static void apply_radio_sleep(void) {
  static int applied = -1;
  bool busy = call_on ? call_audio_speaking() || audio_playing() : talking_now || audio_playing() || mood == MOOD_SENDING;
  int want = !settings.power_save ? WIFI_SLEEP_NONE
             : busy ? WIFI_SLEEP_NONE
             : dozing ? WIFI_SLEEP_MAX
                      : WIFI_SLEEP_MIN;
  if (want == applied) return;
  applied = want;
  wifi_set_sleep(want);
}

static int64_t doze_since, doze_total;  // tempo cochilando, para o diagnóstico

// Quanto cochilou desde a última pergunta.
static int64_t doze_taken_ms(void) {
  int64_t total = doze_total + (dozing ? now_ms() - doze_since : 0);
  doze_total = 0;
  if (dozing) doze_since = now_ms();
  return total;
}

static void set_doze(bool on) {
  if (on == dozing || !pm_ok) return;
  dozing = on;
  if (on) doze_since = now_ms();
  else doze_total += now_ms() - doze_since;
  buttons_slow(on);
  apply_radio_sleep();
  if (on) {
    LOGI(TAG, "cochilando");
    sys_doze(true);
  } else {
    sys_doze(false);
    LOGI(TAG, "acordado");
  }
}

void set_screen(bool on) {
  if (on == screen_on) {
    if (on) display_backlight(settings.brightness);
    return;
  }
  screen_on = on;
  motion_policy();
  gestures_policy();
  if (on) {
    set_doze(false);
    display_sleep(false);
    display_flush(fb);  // o que foi desenhado com o painel dormindo
    display_backlight(settings.brightness);
  } else {
    display_backlight(0);
    display_sleep(true);
  }
}

// Um som do app (sounds.h), só com volume e nunca por cima de uma fala. Sempre acompanha algo dito na tela.
// Um som do app, no volume dos Ajustes. Enquanto o Charm toca para ser encontrado, nenhum outro som entra no meio
// (o volume está no máximo e o que chega espera na tela).
void cue(sound_id_t id) {
  if (settings.volume && !finding) audio_cue(id);
}

// Passa ao agente `index`; `m`: de que lado ele entra (MOTION_NONE: sem deslizar). Só a parte abaixo da barra de
// status desliza: o relógio e a bateria ficam no lugar.
static void choose(int index, motion_t m) {
  if (!agent_count) return;
  int next = (index + agent_count) % agent_count;
  if (next != current && m != MOTION_NONE) motion_next_band(m, ui_home_band_top(), screen()->h);
  current = next;
  link_select(current);
  LOGI(TAG, "falando com %s", agents[current].name);
  set_mood(MOOD_IDLE);
}

// Para onde vai a espera de uma fala, em ms desde que a pessoa soltou o botão (0: ainda não aconteceu). A última
// conversa fica nas estatísticas do minuto, para ler na placa de verdade o que o simulador só estima.
static struct {
  int64_t released, sent, heard, text;
} turn;

// Ms desde a soltura do botão até `at` (ms), ou -1 se ainda não houve.
static int since_release(int64_t at) { return turn.released && at > turn.released ? (int)(at - turn.released) : -1; }

// Por que não dá para falar com o agente agora, ou NULL se dá.
static const char *talk_blocker(void) {
  if (link_online()) return NULL;
  if (!server_paired()) return "Conecte ao agentes.chat nos Ajustes";
  if (wifi_status().state != WIFI_CONNECTED) return "Sem Wi-Fi";
  return link_last_error()[0] ? link_last_error() : "Ainda conectando ao servidor…";
}

// O servidor atende ligações (anunciou "call" no `ready`).

// Grava enquanto BOOT (ou o dedo, `by_touch`) estiver apertado e manda ao agente escolhido. `app`: o app do Charm de
// onde veio a fala (link_talk), NULL na conversa comum. true quando foi só um toque curto no BOOT, com a ligação à
// mão: quem chama decide (um segundo toque liga) e diz na tela o que fazer.
static bool talk_by(bool by_touch, const char *app) {
  // Sem conexão, a fala pode ficar guardada para ir quando ela voltar (com um servidor que as recebe).
  char keep_why[96];
  bool keep = false;
  if (talk_blocker()) {
    keep = server_paired() && capture_can_keep(keep_why, sizeof keep_why);
    if (!keep) {
      show_note(talk_blocker(), true, 2500);
      return false;
    }
  }
  audio_stop();
  talking_now = true;
  apply_radio_sleep();
  fast(true);
  listen_touch = by_touch;
  set_mood(MOOD_LISTEN);
  link_talk_begin();  // enquanto fala, o servidor deixa o agente pronto
  cue(SND_RECORD);
  audio_wait_cue();  // o microfone só abre depois dele, para não gravá-lo
  int frames = 0;
  bool held = true, cancelled = false;
  int start_x = 0, start_y = 0;
  if (by_touch) touch_where(&start_x, &start_y);
  int64_t drawn = now_ms();
  while (held && frames + CHUNK <= AUDIO_RATE * MAX_SECONDS) {
    audio_read(rec + frames, CHUNK);
    frames += CHUNK;
    // O corpo acompanha a voz (a 8 quadros por segundo; o I2S guarda o áudio enquanto a tela desenha).
    double sum = 0;
    for (int i = frames - CHUNK; i < frames; i++) sum += (double)rec[i] * rec[i];
    float level = fminf(1.0f, sqrtf(sum / CHUNK) / 3000.0f);
    listen_level = level > listen_level ? level : listen_level * 0.85f;
    if (now_ms() - drawn > 120) {
      drawn = now_ms();
      show_home();
    }
    // Cancelar: PLUS durante a fala; pelo toque, deslizar o dedo para baixo (ou, falando pelo BOOT, tocar ou
    // deslizar na tela). Nada é enviado.
    button_event_t up;
    while (buttons_wait(&up, 0)) {
      if (up.button == BTN_BOOT && !up.pressed) held = false;
      if (up.button == BTN_PLUS && up.pressed) cancelled = true, held = false;
    }
    if (by_touch) {
      int x, y;
      if (!touch_position_now(&x, &y)) held = false;
      else if (y - start_y > 50) cancelled = true, held = false;
    } else if (has_touch && (frames / CHUNK) % 3 == 0) {
      touch_gesture_t g = touch_poll();
      if (g == TOUCH_TAP || g == TOUCH_DOWN || g == TOUCH_LEFT || g == TOUCH_RIGHT) cancelled = true, held = false;
    }
  }
  fast(false);
  talking_now = false;
  const int64_t released = now_ms();
  if (cancelled) {
    apply_radio_sleep();
    listen_level = 0;
    LOGI(TAG, "fala cancelada");
    show_note("Cancelado · nada foi enviado", false, 2000);
    cue(SND_DISCARD);
    if (by_touch)
      while (touch_down_now()) os_delay_ms(30);  // o dedo sai sem virar outro gesto
    return false;
  }
  int cut = AUDIO_RATE * CLICK_MS / 1000;
  int16_t *voice = rec + cut;
  int n = frames > 2 * cut ? frames - 2 * cut : 0;
  if (n < AUDIO_RATE * MIN_TALK_MS / 1000) {
    if (!by_touch && !app && call_available()) return true;
    show_note(by_touch ? "Segure o dedo na tela enquanto fala" : "Segure BOOT enquanto fala", true, 2000);
    return false;
  }
  listen_level = 0;
  audio_normalize(voice, n);
  if (keep) {
    set_mood(MOOD_SENDING);
    bool kept = capture_keep_talk(voice, n, app, agent_count ? agents[current].id : NULL);
    LOGI(TAG, "sem conexão: fala de %.1f s %s", n / (float)AUDIO_RATE, kept ? "guardada" : "não coube");
    if (kept) {
      char line[96];
      int w = capture_waiting();
      if (w == 1) snprintf(line, sizeof line, "Guardada · vai com internet");
      else snprintf(line, sizeof line, "%d falas guardadas", w);
      show_note(line, false, 3500);
      cue(SND_SEND);
    } else {
      show_note("Não deu para guardar a fala · a memória pode estar cheia", true, 3500);
      cue(SND_ERROR);
    }
    return false;
  }
  set_mood(MOOD_SENDING);
  LOGI(TAG, "enviando %.1f s para %s", n / (float)AUDIO_RATE, agents[current].name);
  turn = (typeof(turn)){.released = released};
  if (link_talk(voice, n, app)) {
    turn.sent = now_ms();
    cue(SND_SEND);
  } else {
    show_note("Não deu para enviar", true, 2500);
    cue(SND_ERROR);
  }
  return false;
}

static void call_screen(void);

// BOOT na tela principal: segurado fala; dois toques curtos ligam para o agente (com um servidor que atende).
#define DOUBLE_PRESS_MS 450
static void talk(void) {
  if (!talk_by(false, NULL)) return;
  button_event_t e;
  int64_t until = now_ms() + DOUBLE_PRESS_MS;
  while (now_ms() < until)
    if (buttons_wait(&e, 30) && e.button == BTN_BOOT && e.pressed) {
      int64_t up_by = now_ms() + 2000;  // o segundo toque termina antes de a ligação ler o BOOT
      while (now_ms() < up_by && !(buttons_wait(&e, 50) && e.button == BTN_BOOT && !e.pressed)) {
      }
      call_screen();
      return;
    }
  show_note("Segure BOOT para falar · dois toques ligam", true, 2500);
}

static int home_hold_ms(void) { return settings.touch_talk ? TALK_HOLD_MS : CLOCK_HOLD_MS; }

// Abre a próxima resposta da fila, se houver.
static void open_next_reply(void) {
  if (finding || call_on || mural_showing()) return;  // as respostas esperam: nada toca por cima do som de quem
                                                     // procura o Charm, nem por cima da ligação ou de uma tela de
                                                     // agente aberta
  if (reply_open || !reply_queued) return;
  reply_now = reply_queue[0];
  memmove(reply_queue, reply_queue + 1, (reply_queued - 1) * sizeof(link_event_t));
  reply_queued--;
  int i = link_agent_index(reply_now.agent);
  reply_agent = i >= 0 ? agents[i] : PLACEHOLDER;
  reply_open = true;
  LOGI(TAG, "resposta aberta (%s)", reply_agent.name);
  reply_page = 0;
  reply_follow = true;
  reply_since = now_ms();
  last_activity = reply_since;
  if (!screen_on) set_screen(true);
  LOGI(TAG, "%s %s: %s", reply_agent.name,
           reply_now.failed ? "não respondeu" : reply_now.ask ? "pede" : "respondeu", reply_now.reply.text);
  if (reply_is_sticker()) LOGI(TAG, "figurinha de %s: %s", reply_agent.name, reply_now.sticker);
  show_reply();
  // A voz da resposta, quando há, já a anuncia; o som é para o pedido, o aviso e a resposta sem voz.
  bool spoken = reply_now.reply.stream || (reply_now.reply.pcm && reply_now.reply.frames);
  if (reply_now.ask) cue(SND_ATTENTION);
  else if (reply_now.failed) cue(SND_ERROR);
  else if (!spoken) cue(SND_REPLY);
  if (reply_now.reply.stream) {
    audio_play_stream(reply_now.reply.stream);  // toca enquanto chega; o tocador solta a fala
    reply_now.reply.stream = NULL;
  } else if (reply_now.reply.pcm && reply_now.reply.frames) {
    audio_play(reply_now.reply.pcm, reply_now.reply.frames);  // o tocador libera o áudio
    reply_now.reply.pcm = NULL;
  }
}

static void close_reply(void) {
  if (!reply_open) return;
  bool interrupted = audio_speaking();
  audio_stop();
  if (interrupted) cue(SND_STOP);  // fechou no meio da fala: o som diz que parou
  int read = link_agent_index(reply_now.agent);  // quem respondeu foi lido: sai o "terminou"
  if (read >= 0 && read < agent_count) states[read].done = false;
  link_event_free(&reply_now);
  reply_open = false;
  last_activity = now_ms();
  if (!reply_queued && dec_open < 0 && decision_count && !focus_active()) {  // o pedido que esperava (em foco, espera)
    dec_open = decision_count - 1;
    dec_status[0] = 0;
    dec_warn = false;
    dec_sent_at = 0;
    decision_opened(dec_open);
  }
  if (reply_queued) open_next_reply();
  else {
    motion_next(MOTION_FROM_TOP);  // a tela principal desce por cima, como quem puxa a resposta para baixo
    show_home();
  }
}


static void open_decision(int i) {
  dec_open = i;
  decision_opened(i);
  dec_status[0] = 0;
  dec_warn = false;
  dec_sent_at = 0;
  last_activity = now_ms();
  if (!screen_on) set_screen(true);
  show_decision();
}

static void close_decision(void) {
  dec_open = -1;
  dec_sent_at = 0;
  show_home();
}

void app_overlay_closed(void) {
  int held = -1;
  for (int k = 0; k < decision_count; k++)
    if (dec_held[0] && strcmp(decisions[k].id, dec_held) == 0) held = k;
  dec_held[0] = 0;
  if (reply_queued && !reply_open) open_next_reply();  // e o pedido abre quando ela fechar (close_reply)
  else if (held >= 0 && !reply_open && dec_open < 0 && !finding) open_decision(held);
  else redraw();
}

bool decisions_show_waiting(void) {
  if (dec_open < 0 && decision_count && !reply_open) open_decision(0);
  return dec_open >= 0;
}

// Manda a resposta ao servidor (e diz na tela que mandou). `choice` só vale com LINK_ANSWER_CHOICE.
static void decision_send(link_answer_t answer, int choice) {
  if (dec_open < 0 || dec_sent_at) return;
  decision_t *d = &decisions[dec_open];
  if (!link_online()) {
    strlcpy(dec_status, "Sem conexão · tente de novo", sizeof dec_status);
    dec_warn = true;
  } else {
    link_decide(d->id, answer, choice);
    if (answer != LINK_ANSWER_SEEN) cue(answer == LINK_ANSWER_NO ? SND_DISCARD : SND_APPROVED);
    if (answer == LINK_ANSWER_CHOICE) snprintf(dec_status, sizeof dec_status, "Enviando: %.40s…", d->x.options[choice]);
    else if (answer == LINK_ANSWER_SEEN) strlcpy(dec_status, "Enviando…", sizeof dec_status);
    else strlcpy(dec_status, answer == LINK_ANSWER_YES ? "Enviando: sim…" : "Enviando: não…", sizeof dec_status);
    dec_warn = false;
    dec_sent_at = now_ms();
  }
  show_decision();
}

static void decision_answer(bool yes) {
  if (dec_open < 0 || dec_sent_at) return;
  if (yes && decision_locked(&decisions[dec_open])) {  // aceitar o que não leu inteiro: não
    strlcpy(dec_status, "Leia o texto até o fim para aceitar", sizeof dec_status);
    dec_warn = true;
    show_decision();
    return;
  }
  decision_send(yes ? LINK_ANSWER_YES : LINK_ANSWER_NO, 0);
}

// A próxima página do texto (da última volta à primeira, para reler).
static void decision_page(void) {
  decision_t *d = &decisions[dec_open];
  if (d->pages < 2 || dec_sent_at) return;
  d->page = (d->page + 1) % d->pages;
  if (d->page > d->seen) d->seen = d->page;
  dec_status[0] = 0;
  dec_warn = false;
  show_decision();
}

// Um toque num ponto da tela do pedido (já resolvido por ui_decision_hit).
static void decision_touched(ui_decision_hit_t hit, int option) {
  const decision_t *d = &decisions[dec_open];
  switch (hit) {
    case DEC_HIT_TEXT:
      decision_page();
      break;
    case DEC_HIT_NO:
      decision_answer(false);
      break;
    case DEC_HIT_YES:  // "Entendi" (só avisa) ou aceitar
      if (d->x.mode == LINK_DEC_OPEN_APP) decision_send(LINK_ANSWER_SEEN, 0);
      else decision_answer(true);
      break;
    case DEC_HIT_OPTION:
      decision_send(LINK_ANSWER_CHOICE, option);
      break;
    case DEC_HIT_NONE:
      break;
  }
}

// Respostas rápidas: escolhe a opção `option` da pergunta na tela e passa à próxima (ou à conferência).
static void quick_pick(int option) {
  decision_t *d = &decisions[dec_open];
  if (dec_sent_at || d->step >= d->x.step_count) return;
  d->picks[d->step++] = option;
  d->selected = d->step < d->x.step_count && d->picks[d->step] >= 0 ? d->picks[d->step] : 0;
  dec_status[0] = 0;
  dec_warn = false;
  show_decision();
}

// Volta uma pergunta (na primeira, fecha: o pedido segue esperando, e tocar no agente abre de novo).
static void quick_back(void) {
  decision_t *d = &decisions[dec_open];
  if (dec_sent_at) return;
  if (d->step == 0) return close_decision();
  d->step--;
  d->selected = d->picks[d->step] >= 0 ? d->picks[d->step] : 0;
  dec_status[0] = 0;
  dec_warn = false;
  show_decision();
}

// Da conferência, de volta à primeira pergunta (o que já foi escolhido fica realçado).
static void quick_redo(void) {
  decision_t *d = &decisions[dec_open];
  if (dec_sent_at) return;
  d->step = 0;
  d->selected = d->picks[0] >= 0 ? d->picks[0] : 0;
  dec_status[0] = 0;
  dec_warn = false;
  show_decision();
}

// Manda todas as respostas de uma vez; o servidor confere e responde (LINK_DECIDED).
static void quick_send(void) {
  decision_t *d = &decisions[dec_open];
  if (dec_sent_at || d->step < d->x.step_count) return;
  if (!link_online()) {
    strlcpy(dec_status, "Sem conexão · tente de novo", sizeof dec_status);
    dec_warn = true;
  } else {
    link_decide_steps(d->id, d->picks, d->x.step_count);
    cue(SND_APPROVED);
    strlcpy(dec_status, "Enviando as respostas…", sizeof dec_status);
    dec_warn = false;
    dec_sent_at = now_ms();
  }
  show_decision();
}

// O toque numa resposta rápida: a opção, Enviar ou Refazer; segurar fala (se "Segurar tela fala"); deslizar para
// baixo volta uma pergunta.
static void decision_talk(bool by_touch);
static void quick_touched(touch_gesture_t g, int tx, int ty) {
  const decision_t *d = &decisions[dec_open];
  int agent_at = link_agent_index(d->agent), option = 0;
  ui_quick_t q;
  quick_view(d, agent_at >= 0 ? &agents[agent_at] : &PLACEHOLDER, &q);
  ui_quick_hit_t hit = ui_quick_hit(&q, tx, ty, &option);
  if (g == TOUCH_TAP || g == TOUCH_DOUBLE) {
    if (hit == QUICK_HIT_OPTION) quick_pick(option);
    else if (hit == QUICK_HIT_SEND) quick_send();
    else if (hit == QUICK_HIT_REDO) quick_redo();
  } else if (g == TOUCH_HOLD && hit == QUICK_HIT_NONE && settings.touch_talk) {
    decision_talk(true);
  } else if (g == TOUCH_DOWN) {
    quick_back();
  }
}

// BOOT, um aperto curto: confirma o que está na tela (a opção realçada, "Entendi", recusar, aceitar). Com o texto por
// ler, avança a página.
static void decision_boot(void) {
  decision_t *d = &decisions[dec_open];
  if (is_quick(d)) {
    if (d->step >= d->x.step_count) return quick_send();
    if (board()->plus) return quick_pick(d->selected);
    strlcpy(dec_status, "Toque na opção que quer", sizeof dec_status);  // sem PLUS, a opção é pelo toque
    dec_warn = false;
    return show_decision();
  }
  if (d->x.option_count >= 2) {
    if (board()->plus) {
      decision_send(LINK_ANSWER_CHOICE, d->selected);
    } else {  // sem PLUS não há como trocar a opção por botão: só pelo toque
      strlcpy(dec_status, "Toque na opção que quer", sizeof dec_status);
      dec_warn = false;
      show_decision();
    }
  } else if (d->x.mode == LINK_DEC_OPEN_APP) {
    decision_send(LINK_ANSWER_SEEN, 0);
  } else if (d->x.mode == LINK_DEC_REFUSE_ONLY) {
    decision_answer(false);
  } else if (decision_locked(d)) {
    decision_page();
  } else {
    decision_answer(true);
  }
}

// PLUS: troca a opção; nos outros pedidos, recusa.
static void decision_plus(void) {
  decision_t *d = &decisions[dec_open];
  if (is_quick(d)) {
    if (d->step >= d->x.step_count) return quick_redo();
    d->selected = (d->selected + 1) % d->x.steps[d->step].option_count;
    dec_status[0] = 0;
    return show_decision();
  }
  if (d->x.option_count >= 2) {
    d->selected = (d->selected + 1) % d->x.option_count;
    dec_status[0] = 0;
    show_decision();
  } else if (d->x.mode != LINK_DEC_OPEN_APP) {
    decision_answer(false);
  }
}

// Tira da fila o que passou do prazo, dizendo "O pedido venceu".
static void decisions_expire(void) {
  static int64_t last;
  if (now_ms() - last < 1000) return;
  last = now_ms();
  for (int i = decision_count - 1; i >= 0; i--) {
    if (!decision_expired(&decisions[i])) continue;
    bool shown = dec_open == i;
    LOGI(TAG, "pedido venceu: %s", decisions[i].title);
    decision_remove(i);
    dec_sent_at = shown ? 0 : dec_sent_at;
    if (shown || (screen_on && !reply_open && mood == MOOD_IDLE)) show_note("O pedido venceu", false, 3500);
    else if (!reply_open) show_home();
  }
}

// Responder com a voz em vez de sim ou não: a fala vai para a conversa com o agente que pediu.
static void decision_talk(bool by_touch) {
  int i = link_agent_index(decisions[dec_open].agent);
  dec_open = -1;
  if (i >= 0 && i != current) choose(i, MOTION_NONE);
  talk_by(by_touch, NULL);
}

typedef enum { OPEN_NOTHING, OPEN_WIFI, OPEN_PAIRING, OPEN_UPDATE, OPEN_SELFTEST, OPEN_SHUTDOWN } settings_exit_t;

static void settings_changed(int sel) {
  if (sel == SET_VOLUME) {
    audio_volume(settings.volume);
    cue(SND_REPLY);  // o volume novo, ouvido
  } else if (sel == SET_BRIGHTNESS) {
    display_backlight(settings.brightness);
  } else if (sel == SET_POWER_SAVE) {
    apply_radio_sleep();
  } else if (sel == SET_SPEAK) {
    link_set_speak(settings.speak);
  } else if (sel == SET_LIFT_WAKE) {
    gestures_policy();
  } else if (sel == SET_TOUCH_TALK) {
    touch_set_hold_ms(700);  // dentro dos Ajustes; na tela principal vale home_hold_ms()
  } else if (sel == SET_HOME) {
    LOGI(TAG, "tela principal: %s", settings.home_info ? "agente menor com relógio" : "agente grande");
  } else if (sel == SET_NOTICES || sel == SET_MORNING) {
    avisos_prefs();
  }
}

static bool clocks_tick(void);

// Espera um botão ou um gesto (até `ms`). Devolve false se nada aconteceu, ou se o alarme ou o temporizador tocou no
// meio (a tela de quem chamou precisa ser desenhada de novo).
bool input_wait(button_event_t *e, touch_gesture_t *g, int ms) {
  *g = TOUCH_NONE;
  motion_policy();
  int64_t until = now_ms() + ms;
  while (now_ms() < until) {
    if (clocks_tick()) return false;
    if (buttons_wait(e, has_touch ? 30 : ms)) {
      last_activity = now_ms();
      return true;
    }
    if (has_touch && (*g = touch_poll()) != TOUCH_NONE) {
      e->pressed = false;
      last_activity = now_ms();
      return true;
    }
  }
  return false;
}

// Espera até `ms` por um pedido de voltar: PWR (onde chega ao processador) ou deslizar para baixo ou para a
// direita na tela. Usado nas telas de espera (Wi-Fi, pareamento), que não têm lista para o dedo percorrer.
static bool wants_back(int ms) {
  button_event_t e;
  touch_gesture_t g;
  if (!input_wait(&e, &g, ms)) return false;
  if (g == TOUCH_DOWN || g == TOUCH_RIGHT) return true;
  return g == TOUCH_NONE && e.pressed && e.button == BTN_PWR;
}

static bool is_action(int sel) { return sel == SET_WIFI || sel == SET_SERVER || sel == SET_UPDATE || sel == SET_SELFTEST || sel == SET_SHUTDOWN; }

// Ajustes. Botões: PLUS desce, BOOT entra, PWR sai. Toque: deslizar para baixo desce e para cima sobe, tocar entra,
// deslizar para a direita sai; editando, direita aumenta e esquerda diminui, dois toques ou segurar salva.
static settings_exit_t settings_screen(void) {
  settings_exit_t open = OPEN_NOTHING;
  int sel = 0;
  bool editing = false;
  touch_set_hold_ms(700);
  ui_draw_settings(fb, sel, editing, has_touch);
  present(fb);
  for (;;) {
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 1000)) {
      if (settings.screen_s && now_ms() - last_activity > settings.screen_s * 1000LL) break;
      continue;
    }
    bool pressed = g == TOUCH_NONE && e.pressed;
    bool enter = (pressed && e.button == BTN_BOOT) || g == TOUCH_TAP;
    bool leave = (pressed && e.button == BTN_PWR) || g == TOUCH_RIGHT;
    if (!editing) {
      if ((pressed && e.button == BTN_PLUS)) sel = (sel + 1) % SET_COUNT;
      else if (g == TOUCH_DOWN) sel = sel + 1 < SET_COUNT ? sel + 1 : sel;
      else if (g == TOUCH_UP) sel = sel > 0 ? sel - 1 : 0;
      else if (enter && is_action(sel)) {
        if (sel == SET_SHUTDOWN && g != TOUCH_NONE) {  // pelo toque, desligar pede confirmação
          ui_draw_message(fb, "Desligar?", "Dois toques desliga · deslize cancela");
          present(fb);
          button_event_t e2;
          touch_gesture_t g2 = TOUCH_NONE;
          bool got2;
          do got2 = input_wait(&e2, &g2, 6000);  // o primeiro toque do par chega como TAP: espera o segundo
          while (got2 && (g2 == TOUCH_TAP || (g2 == TOUCH_NONE && !e2.pressed)));
          bool confirm = got2 && (g2 == TOUCH_DOUBLE || (g2 == TOUCH_NONE && e2.button == BTN_BOOT));
          if (!confirm) {
            ui_draw_settings(fb, sel, editing, has_touch);
            present(fb);
            continue;
          }
        }
        open = sel == SET_WIFI ? OPEN_WIFI : sel == SET_SERVER ? OPEN_PAIRING : sel == SET_UPDATE ? OPEN_UPDATE
               : sel == SET_SELFTEST ? OPEN_SELFTEST
                                     : OPEN_SHUTDOWN;
        break;
      } else if (enter) editing = true;
      else if (leave) break;
    } else {
      if ((pressed && e.button == BTN_PWR) || g == TOUCH_DOUBLE || g == TOUCH_HOLD) {
        editing = false;
        settings_save();
      } else if (g == TOUCH_RIGHT || g == TOUCH_LEFT) {
        settings_step(sel, g == TOUCH_RIGHT ? 1 : -1);
        settings_changed(sel);
      } else if (pressed && (e.button == BTN_PLUS || e.button == BTN_BOOT)) {
        settings_step(sel, e.button == BTN_PLUS ? 1 : -1);
        settings_changed(sel);
      }
    }
    ui_draw_settings(fb, sel, editing, has_touch);
    present(fb);
  }
  settings_save();
  touch_set_hold_ms(home_hold_ms());
  LOGI(TAG, "ajustes salvos");
  if (open == OPEN_NOTHING) show_home();
  return open;
}

// ---- Testar a placa ---------------------------------------------------
// Separa defeito de firmware de defeito do aparelho: cada parte da placa é testada por si, com a pessoa confirmando o
// que só ela vê ou ouve. O relatório fica na tela e sai no log numa linha só ("AUTOTESTE ..."), para ir na PR de uma
// placa nova (CONTRIBUTING.md). Roda igual no simulador, que o confere a cada PR.

typedef enum { ST_SKIP, ST_OK, ST_FAIL } st_result_t;

// Uma pergunta de sim ou não: toque ou BOOT = sim; deslize para o lado ou "+" = não. Sem resposta em 15 s: não.
static st_result_t st_ask(const char *title, const char *detail) {
  LOGI(TAG, "autoteste: %s", title);
  ui_draw_message(fb, title, detail);
  present(fb);
  int64_t until = now_ms() + 15000;
  while (now_ms() < until) {
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 500)) continue;
    if (g == TOUCH_TAP || (g == TOUCH_NONE && e.pressed && e.button == BTN_BOOT)) return ST_OK;
    if (g == TOUCH_LEFT || g == TOUCH_RIGHT || (g == TOUCH_NONE && e.pressed && e.button == BTN_PLUS)) return ST_FAIL;
  }
  return ST_FAIL;
}

// Espera um gesto ou um botão pedido (o resto é ignorado), até 10 s.
static st_result_t st_wait(const char *title, const char *detail, touch_gesture_t want_g, int want_b) {
  LOGI(TAG, "autoteste: %s", title);
  ui_draw_message(fb, title, detail);
  present(fb);
  int64_t until = now_ms() + 10000;
  while (now_ms() < until) {
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 500)) continue;
    if (want_g != TOUCH_NONE && g == want_g) return ST_OK;
    if (want_b >= 0 && g == TOUCH_NONE && e.pressed && (int)e.button == want_b) return ST_OK;
  }
  return ST_FAIL;
}

static const char *st_mark(st_result_t r) { return r == ST_OK ? "ok" : r == ST_FAIL ? "FALHOU" : "-"; }

static void selftest(void) {
  const board_info_t *b = board();
  const int panel_w = screen()->w, panel_h = screen()->h;
  st_result_t screen, tap = ST_SKIP, swipe = ST_SKIP, boot, plus = ST_SKIP, pwr = ST_SKIP, mic, speaker;
  touch_set_hold_ms(700);
  LOGI(TAG, "autoteste: começou (%s)", b->name);

  // Tela: as quatro cores cheias, depois a pergunta.
  static const uint16_t colors[] = {0xF800, 0x07E0, 0x001F, 0xFFFF};
  for (int i = 0; i < 4; i++) {
    fill_rect(fb, 0, 0, panel_w, panel_h, colors[i]);
    present(fb);
    os_delay_ms(700);
  }
  screen = st_ask("Vermelho, verde, azul, branco?", b->touch ? "Toque = sim · deslize = não" : "BOOT = sim · + = não");

  // Botões e toque: a pessoa faz o que a tela pede.
  boot = st_wait("Aperte BOOT", "o botão de falar", TOUCH_NONE, BTN_BOOT);
  if (b->plus) plus = st_wait("Aperte +", "o botão dos Ajustes", TOUCH_NONE, BTN_PLUS);
  if (b->pwr) pwr = st_wait("Aperte PWR", "um toque rápido, sem segurar", TOUCH_NONE, BTN_PWR);
  if (b->touch) {
    tap = st_wait("Toque na tela", "um toque rápido", TOUCH_TAP, -1);
    swipe = st_wait("Deslize para a esquerda", "o dedo de um lado ao outro", TOUCH_LEFT, -1);
  }

  // Microfone: 2 s de fala; passa quando o pico sai do ruído.
  LOGI(TAG, "autoteste: Fale por 2 segundos");
  ui_draw_message(fb, "Fale por 2 segundos", "o microfone está ouvindo");
  present(fb);
  int frames = AUDIO_RATE * 2;
  int16_t *rec = os_big_alloc(frames * sizeof(int16_t));
  int peak = 0;
  if (rec) {
    audio_read(rec, frames);
    for (int i = 0; i < frames; i++) {
      int v = rec[i] < 0 ? -rec[i] : rec[i];
      if (v > peak) peak = v;
    }
    os_big_free(rec);
  }
  mic = peak > 1500 ? ST_OK : ST_FAIL;

  // Alto-falante: um som, depois a pergunta.
  ui_draw_message(fb, "Ouça o som", NULL);
  present(fb);
  audio_cue(SND_ATTENTION);
  speaker = st_ask("Ouviu o som?", b->touch ? "Toque = sim · deslize = não" : "BOOT = sim · + = não");

  power_update();
  power_t p = power_get();
  char battery[48];
  if (p.battery) snprintf(battery, sizeof battery, "%u mV, %u%%%s", p.mv, p.percent, p.usb ? ", no USB" : "");
  else snprintf(battery, sizeof battery, "sem bateria%s", p.usb ? ", no USB" : "");

  LOGI(TAG, "AUTOTESTE placa=%s firmware=%s tela=%s boot=%s mais=%s pwr=%s toque=%s deslize=%s microfone=%s(pico %d) "
            "alto-falante=%s bateria=%s",
       b->name, CHARM_FIRMWARE, st_mark(screen), st_mark(boot), st_mark(plus), st_mark(pwr), st_mark(tap),
       st_mark(swipe), st_mark(mic), peak, st_mark(speaker), battery);

  // O relatório: só o que a placa tem. Rola com deslizar ou "+"; toque, BOOT ou PWR sai.
  char mic_text[24];
  snprintf(mic_text, sizeof mic_text, "%s (pico %d)", st_mark(mic), peak);
  const char *all_labels[] = {"Tela", "BOOT", "+", "PWR", "Toque", "Deslizar", "Microfone", "Alto-falante", "Bateria"};
  const st_result_t all[] = {screen, boot, plus, pwr, tap, swipe, ST_OK, speaker, ST_OK};
  const char *labels[9], *values[9];
  int n = 0;
  for (int i = 0; i < 9; i++) {
    if (all[i] == ST_SKIP) continue;
    labels[n] = all_labels[i];
    values[n] = i == 6 ? mic_text : i == 8 ? battery : st_mark(all[i]);
    n++;
  }
  int sel = 0;
  int64_t until = now_ms() + 120000;
  while (now_ms() < until) {
    ui_draw_menu(fb, "Teste da placa", labels, values, n, sel, b->touch ? "deslize rola · toque sai" : "+ rola · BOOT sai");
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 1000)) continue;
    if (g == TOUCH_DOWN || (g == TOUCH_NONE && e.pressed && e.button == BTN_PLUS)) sel = (sel + 1) % n;
    else if (g == TOUCH_UP) sel = sel > 0 ? sel - 1 : 0;
    else if (g != TOUCH_NONE || e.pressed) break;
  }
  touch_set_hold_ms(home_hold_ms());
  show_home();
}

static void wifi_setup_mode(void);

// Ajustes > Wi-Fi: as redes salvas (a conectada com o sinal), "Adicionar rede" enquanto houver menos de 5. Numa rede:
// "Conectar agora" ou "Esquecer". Sem nenhuma salva, vai direto para adicionar.
static void wifi_menu(void) {
  touch_set_hold_ms(700);
  int sel = 0;
  for (;;) {
    wifi_network_t nets[WIFI_MAX_NETWORKS];
    int n = wifi_networks(nets);
    if (n == 0) {
      wifi_setup_mode();
      break;
    }
    wifi_status_t w = wifi_status();
    static char values[WIFI_MAX_NETWORKS + 1][24];
    const char *labels[WIFI_MAX_NETWORKS + 1], *vals[WIFI_MAX_NETWORKS + 1];
    for (int i = 0; i < n; i++) {
      labels[i] = nets[i].ssid;
      bool here = w.state == WIFI_CONNECTED && strcmp(w.ssid, nets[i].ssid) == 0;
      int r = here ? wifi_rssi() : 0;
      snprintf(values[i], sizeof values[i], "%s", !here ? "" : r >= -65 ? "conectada" : r >= -75 ? "sinal médio" : "sinal fraco");
      vals[i] = values[i];
    }
    int count = n;
    if (n < WIFI_MAX_NETWORKS) {
      labels[count] = "Adicionar rede";
      snprintf(values[count], sizeof values[count], "%d de %d", n, WIFI_MAX_NETWORKS);
      vals[count] = values[count];
      count++;
    }
    if (sel >= count) sel = count - 1;
    ui_draw_menu(fb, "Wi-Fi", labels, vals, count, sel,
                 has_touch ? "Deslize · toque escolhe · direita volta" : "PLUS próximo · BOOT escolhe · PWR volta");
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 5000)) {
      if (settings.screen_s && now_ms() - last_activity > settings.screen_s * 1000LL) break;
      continue;  // redesenha: o sinal e a rede atual mudam
    }
    bool pressed = g == TOUCH_NONE && e.pressed;
    if ((pressed && e.button == BTN_PWR) || g == TOUCH_RIGHT) break;
    if (pressed && e.button == BTN_PLUS) sel = (sel + 1) % count;
    else if (g == TOUCH_DOWN) sel = sel + 1 < count ? sel + 1 : sel;
    else if (g == TOUCH_UP) sel = sel > 0 ? sel - 1 : 0;
    else if ((pressed && e.button == BTN_BOOT) || g == TOUCH_TAP) {
      if (sel == n) {  // Adicionar rede
        wifi_setup_mode();
        touch_set_hold_ms(700);
        continue;
      }
      // Uma rede: conectar agora ou esquecer.
      char ssid[33];
      strlcpy(ssid, nets[sel].ssid, sizeof ssid);
      // O lugar da rede (avisos.c): os lembretes "ao chegar em casa" tocam ao conectar a ela.
      enum { NET_CONNECT, NET_PLACE, NET_FORGET, NET_BACK, NET_OPTS };
      const char *opts[NET_OPTS] = {"Conectar agora", "Lugar", "Esquecer esta rede", "Voltar"};
      bool connected = w.state == WIFI_CONNECTED && strcmp(w.ssid, ssid) == 0;
      int o = 0;
      for (;;) {
        const char *net_values[NET_OPTS] = {"", place_label(places_of(ssid)), "", ""};
        ui_draw_menu(fb, ssid, opts, net_values, NET_OPTS, o,
                     has_touch ? "Deslize · toque escolhe · direita volta" : "PLUS próximo · BOOT escolhe · PWR volta");
        present(fb);
        if (!input_wait(&e, &g, 30000)) break;
        pressed = g == TOUCH_NONE && e.pressed;
        if ((pressed && e.button == BTN_PWR) || g == TOUCH_RIGHT) break;
        if (pressed && e.button == BTN_PLUS) o = (o + 1) % NET_OPTS;
        else if (g == TOUCH_DOWN) o = o < NET_OPTS - 1 ? o + 1 : o;
        else if (g == TOUCH_UP) o = o > 0 ? o - 1 : 0;
        else if ((pressed && e.button == BTN_BOOT) || g == TOUCH_TAP) {
          if (o == NET_PLACE) {
            avisos_place_menu(ssid, connected);
            continue;
          }
          char line[80];
          if (o == NET_CONNECT) {
            wifi_connect_to(ssid);
            snprintf(line, sizeof line, "Entrando em %s", ssid);
            ui_draw_message(fb, "Conectando", line);
          } else if (o == NET_FORGET) {
            wifi_forget_network(ssid);
            places_forget(ssid);
            avisos_prefs();
            if (connected) wifi_reconnect();
            snprintf(line, sizeof line, "%s foi esquecida", ssid);
            ui_draw_message(fb, "Rede esquecida", line);
          }
          if (o != NET_BACK) {
            present(fb);
            os_delay_ms(1500);
          }
          break;
        }
      }
    }
  }
  touch_set_hold_ms(home_hold_ms());
}

// Modo de configuração: rede própria com QR code; o celular abre o assistente.
static void wifi_setup_mode(void) {
  wifi_setup_start();
  portal_start();
  ui_draw_setup(fb);
  present(fb);
  set_screen(true);
  bool finished = false;
  for (;;) {
    if (wants_back(200)) break;  // cancelar
    if (portal_done()) {
      finished = true;
      break;
    }
  }
  if (finished) {
    ui_draw_message(fb, "Conectando…", "Saindo da rede de configuração");
    present(fb);
    os_delay_ms(3000);  // tempo para a página receber a resposta
  }
  portal_stop();
  wifi_setup_stop();
  if (finished) {
    for (int i = 0; i < 40 && wifi_status().state != WIFI_CONNECTED; i++) os_delay_ms(500);
    wifi_status_t w = wifi_status();
    ui_draw_message(fb, w.state == WIFI_CONNECTED ? "Conectado" : "Sem conexão",
                    w.state == WIFI_CONNECTED ? w.ssid : "Confira a senha nos Ajustes > Wi-Fi");
    present(fb);
    os_delay_ms(2000);
  }
  last_activity = now_ms();
  show_home();
}

// ---- conectar pelo cabo -----------------------------------------------------------------------------------------
// A página de instalação manda o servidor pela serial (outra tarefa). O laço principal, com o Wi-Fi no ar, para o que
// estiver fazendo e mostra um código desse servidor; um código já na tela dá lugar a um novo.
static bool connect_pending;
static bool connect_publish;  // o próximo pedido de código responde a app_connect_wait
static bool outcome_ready;
static app_connect_outcome_t outcome;

bool app_connect(const char *server) {
  if (!config_set_server(server)) return false;
  server_forget_pairing();  // conectado a outra conta ou a outro servidor: passa a ser deste
  __atomic_store_n(&outcome_ready, false, __ATOMIC_RELEASE);
  __atomic_store_n(&connect_pending, true, __ATOMIC_RELEASE);
  LOGI(TAG, "conectar pelo cabo: pedindo um código novo");
  return true;
}

bool app_connect_result(app_connect_outcome_t *out) {
  if (!__atomic_load_n(&outcome_ready, __ATOMIC_ACQUIRE)) return false;
  *out = outcome;
  return true;
}

void app_connect_wait(app_connect_outcome_t *out, int timeout_ms) {
  for (int waited = 0; waited < timeout_ms; waited += 200) {
    if (app_connect_result(out)) return;
    os_delay_ms(200);
  }
  if (app_connect_result(out)) return;
  memset(out, 0, sizeof *out);
  strlcpy(out->state, wifi_status().state == WIFI_CONNECTED ? "offline" : "nowifi", sizeof out->state);
}

static void publish_outcome(const char *state, const pair_code_t *code) {
  if (!connect_publish) return;
  connect_publish = false;
  memset(&outcome, 0, sizeof outcome);
  strlcpy(outcome.state, state, sizeof outcome.state);
  if (code) snprintf(outcome.code, sizeof outcome.code, "%.3s·%s", code->user_code, code->user_code + 3);
  __atomic_store_n(&outcome_ready, true, __ATOMIC_RELEASE);
}

// O que a pessoa pediu na tela de conectar. Botões: BOOT pede, PLUS troca o QR e o código, PWR sai. Toque: um botão
// da tela (com o QR, qualquer toque volta ao código), deslizar para baixo ou para a direita sai.
// PAIR_INPUT_OTHER: um toque ou botão que não pede nada (só acende a tela apagada).
typedef enum { PAIR_INPUT_NONE, PAIR_INPUT_ASK, PAIR_INPUT_QR, PAIR_INPUT_BACK, PAIR_INPUT_OTHER } pair_input_t;

static pair_input_t pairing_input(int ms, bool showing_qr) {
  button_event_t e;
  touch_gesture_t g;
  if (!input_wait(&e, &g, ms)) return PAIR_INPUT_NONE;
  if (g == TOUCH_DOWN || g == TOUCH_RIGHT) return PAIR_INPUT_BACK;
  if (g == TOUCH_TAP) {
    if (showing_qr) return PAIR_INPUT_QR;
    int x, y;
    touch_where(&x, &y);
    ui_pairing_hit_t hit = ui_pairing_hit(x, y);
    return hit == PAIRING_HIT_ASK ? PAIR_INPUT_ASK : hit == PAIRING_HIT_QR ? PAIR_INPUT_QR : PAIR_INPUT_OTHER;
  }
  if (g != TOUCH_NONE) return PAIR_INPUT_OTHER;
  if (!e.pressed) return PAIR_INPUT_NONE;
  if (e.button == BTN_PWR) return PAIR_INPUT_BACK;
  if (e.button == BTN_PLUS) return PAIR_INPUT_QR;
  if (e.button == BTN_BOOT) return showing_qr ? PAIR_INPUT_QR : PAIR_INPUT_ASK;
  return PAIR_INPUT_OTHER;
}

// "Pedir para conectar": manda o pedido e diz na tela o que deu, e o que fazer quando não deu. false: o código venceu.
static bool ask_to_connect(const pair_code_t *code, char *note, int note_size, bool *warn) {
  ui_draw_pairing(fb, code->user_code, code->url, false, "Pedindo…", false);
  present(fb);
  char name[48];
  ask_result_t r = server_pair_ask(code, name, sizeof name);
  *warn = r != ASK_SENT;
  switch (r) {
    case ASK_SENT:
      snprintf(note, note_size, "Pedido enviado a %s. Confira o código no agentes.chat e aceite.", name[0] ? name : "você");
      cue(SND_SEND);
      return true;
    case ASK_NOBODY:
      strlcpy(note, "Ninguém com Conectar um Charm aberto nesta internet. Abra no agentes.chat e digite este código.", note_size);
      return true;
    case ASK_LIMIT:
      strlcpy(note, "Pedidos demais desta internet. Espere um minuto e peça de novo, ou digite o código.", note_size);
      return true;
    case ASK_GONE:
      return false;
    case ASK_ERROR:
    default:
      strlcpy(note, "O servidor não respondeu. Confira a internet e peça de novo.", note_size);
      return true;
  }
}

// Ainda não conectado: o código na tela até a pessoa aceitar no agentes.chat, digitando-o, pelo pedido daqui ou
// pelo QR.
static void pairing_mode(void) {
  if (wifi_status().state != WIFI_CONNECTED) {
    ui_draw_message(fb, "Sem Wi-Fi", "Conecte o Wi-Fi antes de conectar ao agentes.chat");
    present(fb);
    os_delay_ms(2500);
    show_home();
    return;
  }
  set_screen(true);
  touch_set_hold_ms(700);
  for (;;) {  // um código novo a cada volta (o anterior venceu, ou chegou outro servidor pelo cabo)
    if (__atomic_exchange_n(&connect_pending, false, __ATOMIC_ACQ_REL)) {
      connect_publish = true;
      set_screen(true);  // pelo cabo: a pessoa está olhando para o Charm
      last_activity = now_ms();
    }
    ui_draw_message(fb, "Conectando…", "Pedindo um código ao servidor");
    present(fb);
    pair_code_t code;
    if (!server_pair_start(&code)) {
      publish_outcome("offline", NULL);
      ui_draw_message(fb, "Servidor fora do ar", "Confira o endereço nos Ajustes > Wi-Fi");
      present(fb);
      os_delay_ms(3000);
      break;
    }
    publish_outcome("code", &code);
    wifi_setup_next_url(code.url);  // quem configurou pelo USB recebe o mesmo link na página de instalação
    char note[160] = "";
    bool warn = false, show_qr = false, redraw = true;
    pair_state_t st = PAIR_WAITING;
    bool cancel = false, again = false;
    while (st == PAIR_WAITING && !cancel && !again) {
      int64_t until = now_ms() + code.interval_s * 1000LL;
      while (now_ms() < until && !cancel && !again) {
        if (redraw) {
          ui_draw_pairing(fb, code.user_code, code.url, show_qr, note, warn);
          present(fb);
          redraw = false;
        }
        pair_input_t in = pairing_input(100, show_qr);
        // A tela apaga no tempo dos Ajustes, como nas outras: uma imagem parada no brilho cheio por muito tempo fica
        // marcada no painel. O código continua valendo; qualquer toque ou botão só acende a tela de novo.
        if (in != PAIR_INPUT_NONE && !screen_on) {
          set_screen(true);
          redraw = true;
          continue;
        }
        if (screen_on && settings.screen_s && now_ms() - last_activity > settings.screen_s * 1000LL) set_screen(false);
        if (in == PAIR_INPUT_BACK) cancel = true;
        else if (in == PAIR_INPUT_QR) show_qr = !show_qr, redraw = true;
        else if (in == PAIR_INPUT_ASK) {
          if (!ask_to_connect(&code, note, sizeof note, &warn)) st = PAIR_EXPIRED;
          redraw = true;
          if (st == PAIR_EXPIRED) break;
        }
        again = __atomic_load_n(&connect_pending, __ATOMIC_ACQUIRE);
      }
      if (cancel || again || st == PAIR_EXPIRED) break;
      st = server_pair_poll(&code);
      if (st == PAIR_ERROR) st = PAIR_WAITING;  // uma falha de rede: tenta de novo
    }
    if (cancel) break;
    if (again || st == PAIR_EXPIRED) continue;
    set_screen(true);  // o resultado aparece mesmo com a tela apagada
    if (st == PAIR_DONE) {
      server_pairing_t p;
      server_pairing(&p);
      ui_draw_message(fb, "Conectado", p.org);
      present(fb);
      cue(SND_DONE);
      os_delay_ms(2500);
    } else {  // recusado
      ui_draw_message(fb, "Não conectado", "Recusado. Para tentar de novo: Ajustes > agentes.chat");
      present(fb);
      os_delay_ms(3000);
    }
    break;
  }
  last_activity = now_ms();
  show_home();
}

// Desliga: na bateria, solta a trava de energia e a placa apaga. No USB a placa continua alimentada: então dorme
// fundo (tela, Wi-Fi e áudio desligados) até um botão ser apertado (PWR, ou BOOT onde o PWR não chega ao
// processador), o que reinicia o Charm.
static void power_off(const char *why) {
  LOGI(TAG, "desligando: %s", why);
  audio_stop();
  link_stop();
  ui_draw_message(fb, "Desligando", why);
  present(fb);
  set_screen(true);
  os_delay_ms(1200);
  power_latch(false);
  os_delay_ms(600);
  // Ainda aqui: está no USB.
  power_latch(true);
  ui_draw_message(fb, "Desligado", board()->pwr ? "Ligado no USB · aperte PWR para ligar" : "Ligado no USB · aperte BOOT para ligar");
  present(fb);
  os_delay_ms(1800);
  set_screen(false);
  sys_power_off();  // espera soltar o botão e dorme até ele
}

static void pairing_then_connect(void) {
  pairing_mode();
  if (server_paired()) link_start();
}

// Uma resposta para a fila das que esperam a tela: a fila fica com o texto e o áudio do evento.
static void reply_enqueue(link_event_t *e) {
  if (reply_queued == REPLY_QUEUE) {  // fila cheia: a mais antiga sai
    link_event_free(&reply_queue[0]);
    memmove(reply_queue, reply_queue + 1, (REPLY_QUEUE - 1) * sizeof(link_event_t));
    reply_queued--;
  }
  reply_queue[reply_queued++] = *e;
  e->reply.text = NULL;
  e->reply.pcm = NULL;
  e->reply.stream = NULL;  // e com a fala em fluxo (liberar aqui apagava a fala enquanto tocava)
}

void handle_link(link_event_t *e) {
  int i = link_agent_index(e->agent);
  agent_state_t *st = i >= 0 ? &states[i] : NULL;
  switch (e->type) {
    case LINK_ONLINE:
      LOGI(TAG, "conversa pronta no workspace %s", e->text);
      trial_confirm();
      if (update_failed[0]) {
        link_update_status("failed", update_failed);
        update_failed[0] = 0;
      }
      if (find_unreported) {  // parou sem conexão: o app ainda mostra "Tocando"
        link_find_status("stopped", find_unreported);
        find_unreported = NULL;
      }
      if (finding) link_find_status("ringing", NULL);  // a conexão caiu e voltou no meio da procura
      tz_online();
      capture_online();  // os atalhos novos; o que estava guardado começa a ir (capture_tick)
      reminders_report();  // o que a pessoa escolheu (ou o que não tocou) sem conexão
      mural_online();      // e o que marcou nas telas dos agentes
      avisos_online();     // os avisos vistos, as chegadas e saídas e a primeira tela do dia, sem conexão
      // O servidor manda de novo o que ainda espera; o que foi decidido no app enquanto estava fora some daqui.
      while (decision_count) decision_remove(0);
      refresh_agents();
      set_mood(MOOD_IDLE);
      break;
    case LINK_AGENTS:
      refresh_agents();
      redraw();
      break;
    case LINK_OFFLINE:
      memset(states, 0, sizeof states);
      redraw();
      break;
    case LINK_SENT:
      if (st) st->busy = true, st->typing = false;
      set_mood(MOOD_IDLE);
      break;
    case LINK_HEARD:
      if (turn.released && !turn.heard) turn.heard = now_ms();
      if (!e->text[0]) show_note("Não entendi. Tente de novo.", true, 2500);
      else {
        LOGI(TAG, "ouvido: %s", e->text);
        char said[220];
        snprintf(said, sizeof said, "Você: %s", e->text);
        if (i == current) show_note(said, false, 3000);
      }
      break;
    case LINK_THINKING:
    case LINK_TYPING:
      if (st) st->busy = true, st->typing = e->type == LINK_TYPING, st->done = false;
      if (i == current && !reply_open) show_home();
      break;
    case LINK_IDLE:
      // Terminou: fica verde até a pessoa abrir a conversa (se não estava olhando para ele agora).
      // A resposta dele aberta na tela já é a leitura: não marca.
      if (st && st->busy && (i != current || !screen_on || (reply_open && link_agent_index(reply_now.agent) != i)))
        st->done = true;
      if (st) st->busy = st->typing = false, st->line[0] = 0;
      if (!reply_open) show_home();
      break;
    case LINK_STATUS:
      if (st) strlcpy(st->line, e->text, sizeof st->line);
      if (i == current && !reply_open) show_home();
      break;
    case LINK_WORK:
      if (st) {
        if (st->work_live && !e->live) st->done = true;  // o trabalho em segundo plano acabou
        st->work_live = e->live;
        strlcpy(st->work, e->text, sizeof st->work);
        st->work_next = e->next_s > 0 ? now_ms() + e->next_s * 1000LL : 0;
      }
      if (!reply_open) show_home();
      break;
    case LINK_REPLY:
      // A primeira resposta depois da fala (uma que o agente mandou sozinho, bem depois, não conta).
      if (turn.released && !turn.text && !e->history && now_ms() - turn.released < 120000) {
        turn.text = now_ms();
        LOGI(TAG, "espera: enviou +%d ms, ouviu +%d, texto +%d", since_release(turn.sent), since_release(turn.heard),
             since_release(turn.text));
      }
      reply_enqueue(e);
      open_next_reply();
      break;
    case LINK_LAST: {
      // A última conversa com um agente, aberta na tela de resposta (sem fala), para ler de novo.
      const char *reply = e->reply.text ? e->reply.text : "";
      if (!e->text[0] && !reply[0]) {
        char line[96];
        snprintf(line, sizeof line, "Ainda sem conversa com %s", i >= 0 ? agents[i].name : "este agente");
        show_note(line, false, 2500);
        break;
      }
      if (st) st->done = false;
      size_t size = strlen(e->text) + strlen(reply) + 16;
      char *text = malloc(size);
      if (!text) break;
      if (e->text[0] && reply[0]) snprintf(text, size, "Você: %s\n\n%s", e->text, reply);
      else if (e->text[0]) snprintf(text, size, "Você: %s", e->text);
      else snprintf(text, size, "%s", reply);
      link_event_t r = {.type = LINK_REPLY, .history = true};
      strlcpy(r.agent, e->agent, sizeof r.agent);
      r.reply.text = text;
      if (reply_queued == REPLY_QUEUE) {
        link_event_free(&reply_queue[REPLY_QUEUE - 1]);
        reply_queued--;
      }
      memmove(reply_queue + 1, reply_queue, reply_queued * sizeof(link_event_t));  // vai na frente
      reply_queue[0] = r;
      reply_queued++;
      if (mood == MOOD_NOTE) set_mood(MOOD_IDLE);
      open_next_reply();
      break;
    }
    case LINK_DECISION: {
      int at = -1;
      for (int k = 0; k < decision_count; k++)
        if (strcmp(decisions[k].id, e->id) == 0) at = k;
      if (at >= 0) break;  // já na lista (o servidor manda de novo ao reconectar)
      if (e->dec && e->dec->expires_at && time(NULL) > 1735689600 && e->dec->expires_at <= time(NULL)) {
        LOGI(TAG, "pedido já vencido: %s", e->text);
        break;
      }
      {
        if (decision_count == DECISIONS) decision_remove(0);  // a mais antiga sai (segue no app)
        at = decision_count++;
        decision_t *d = &decisions[at];
        strlcpy(d->id, e->id, sizeof d->id);
        strlcpy(d->agent, e->agent, sizeof d->agent);
        strlcpy(d->title, e->text, sizeof d->title);
        strlcpy(d->yes, e->yes[0] ? e->yes : "Sim", sizeof d->yes);
        strlcpy(d->no, e->no[0] ? e->no : "Não", sizeof d->no);
        d->detail = e->reply.text;
        e->reply.text = NULL;
        memset(&d->x, 0, sizeof d->x);
        if (e->dec) d->x = *e->dec;
        d->page = d->seen = d->selected = d->step = 0;
        for (int k = 0; k < LINK_DEC_STEPS; k++) d->picks[k] = -1;
        ui_decision_t v;
        decision_view(d, &PLACEHOLDER, &v);
        d->pages = ui_decision_pages(&v);
      }
      LOGI(TAG, "pedido: %s", decisions[at].title);
      if (avisos_hold_decision()) break;  // em foco: espera em silêncio, e aparece no resumo ao sair
      cue(SND_ATTENTION);
      if (!reply_open && dec_open < 0 && !finding && !call_on && !mural_showing()) open_decision(at);
      else if (mural_showing()) strlcpy(dec_held, decisions[at].id, sizeof dec_held);
      else if (!screen_on) set_screen(true);
      break;
    }
    case LINK_FIND:
      find_start(e->text, e->next_s);
      break;
    case LINK_FIND_STOP:
      find_stop(FIND_APP);
      break;
    case LINK_REMINDER:
      reminder_event(e->rem);
      break;
    case LINK_VIEW:
    case LINK_VIEW_CLOSE:
      // Por cima da tela principal ou de uma resposta, a tela nova abre; por cima do resto, espera no Mural.
      mural_event(e, !call_on && !finding && dec_open < 0 && !mural_showing());
      break;
    case LINK_NOTICE:
      avisos_notice(e->notice);  // aparece pela volta do relógio (clocks_tick), quando a tela pode
      break;
    case LINK_CALL_READY:
    case LINK_CALL_END:
      break;  // fora da tela da ligação: de uma ligação que já acabou aqui
    case LINK_REC_DONE: {
      char line[sizeof e->text + 16];
      snprintf(line, sizeof line, "Ata na DM: %s", e->text[0] ? e->text : "a gravação");
      LOGI(TAG, "%s", line);
      cue(SND_SEND);
      show_note(line, false, 6000);
      break;
    }
    case LINK_UPDATE:
      LOGI(TAG, "o app pediu a atualização para %s", e->text);
      update_flow(true);
      show_home();
      break;
    case LINK_OFFER: {
      bool fresh = !update_pending() || strcmp(update_pending(), e->text) != 0;
      update_offered(e->text);
      LOGI(TAG, "versão %s disponível%s", e->text, e->live ? " (importante)" : "");
      // Diz uma vez por versão, só com o Charm parado: nunca no meio de uma conversa ou de uma decisão.
      if (fresh && mood == MOOD_IDLE && !reply_open && dec_open < 0) {
        // Curta para caber numa linha da tela de 240 px: a versão completa fica em Ajustes > Atualizar.
        char line[80];
        if (e->live)
          strlcpy(line, "Importante: Ajustes > Atualizar", sizeof line);
        else
          snprintf(line, sizeof line, "Nova %.12s · Ajustes > Atualizar", e->text);
        show_note(line, false, 4000);
      }
      break;
    }
    case LINK_DECIDED:
      for (int k = 0; k < decision_count; k++) {
        if (strcmp(decisions[k].id, e->id) != 0) continue;
        bool shown = dec_open == k;
        if (e->live) {
          bool only_seen = decisions[k].x.mode == LINK_DEC_OPEN_APP;
          decision_remove(k);
          if (shown) {
            dec_sent_at = 0;
            show_note(e->text[0] ? e->text : only_seen ? "Certo · o pedido segue no app" : "Decidido", false, 2500);
          } else if (!reply_open) show_home();
        } else if (shown) {
          strlcpy(dec_status, e->text, sizeof dec_status);
          dec_warn = true;
          dec_sent_at = 0;
          show_decision();
        }
        break;
      }
      break;
    case LINK_ERROR:
      LOGW(TAG, "servidor: %s", e->text);
      show_note(e->text[0] ? e->text : "Erro no servidor", true, 3000);
      break;
    case LINK_UNAUTHORIZED:
      LOGW(TAG, "o Charm foi removido no agentes.chat");
      find_stop(FIND_APP);  // quem o procurava já não pode parar o som pelo app
      link_stop();
      server_forget_pairing();
      agent_count = 0;
      ui_draw_message(fb, "Charm removido", "Conecte de novo nos Ajustes");
      present(fb);
      set_screen(true);
      os_delay_ms(3000);
      show_home();
      break;
  }
}

// Botões e toque com uma resposta aberta.
static void reply_input(const button_event_t *e, touch_gesture_t g) {
  bool next = g == TOUCH_TAP || g == TOUCH_LEFT || g == TOUCH_UP || (e && e->pressed && e->button == BTN_PLUS);
  bool back = g == TOUCH_RIGHT;
  if (g == TOUCH_DOWN) {
    // Deslizar para baixo sai, em qualquer página: é a saída das placas sem PWR (a dica na tela diz isso).
    LOGI(TAG, "resposta fechada pelo toque (deslizou para baixo)");
    close_reply();
  } else if (next || back) {
    int page = reply_page + (next ? 1 : -1);
    reply_follow = false;  // navegou: a fala segue tocando, as páginas ficam com a pessoa
    if (page >= 0 && page < reply_pages) {
      reply_page = page;
      show_reply();
    }
  } else if (e && e->pressed && e->button == BTN_PWR) {
    close_reply();
  } else if (e && e->pressed && e->button == BTN_BOOT) {
    // Responder a quem falou: ele vira o escolhido.
    int i = link_agent_index(reply_now.agent);
    bool ask = reply_now.ask;
    close_reply();
    if (ask) return;
    if (i >= 0 && i != current) {
      current = i;
      link_select(i);
    }
    if (!reply_open) talk();
  }
}

// O som de "Encontrar dispositivo": tons simples, no máximo de altura (os sons do app são suaves demais para achar o
// Charm numa mochila).
typedef struct {
  int hz, ms, gap;
} tone_t;

// Toca a sequência com a altura `amp` (até 32000), acima do volume dos Ajustes.
static void tones_play(const tone_t *tones, int count, int amp) {
  size_t frames = 0;
  for (int i = 0; i < count; i++) frames += (tones[i].ms + tones[i].gap) * AUDIO_RATE / 1000;
  int16_t *pcm = os_big_calloc(frames, sizeof(int16_t));
  if (!pcm) return;
  size_t at = 0;
  for (int i = 0; i < count; i++) {
    int n = tones[i].ms * AUDIO_RATE / 1000, edge = AUDIO_RATE / 200;  // 5 ms de rampa: sem estalo
    for (int k = 0; k < n; k++) {
      float env = k < edge ? (float)k / edge : k > n - edge ? (float)(n - k) / edge : 1;
      pcm[at + k] = (int16_t)(amp * env * sinf(2 * (float)M_PI * tones[i].hz * k / AUDIO_RATE));
    }
    at += n + tones[i].gap * AUDIO_RATE / 1000;
  }
  audio_play(pcm, frames);
}

// O som de quem procura: quatro notas agudas (as que o alto-falante pequeno mais entrega) e uma pausa, no máximo de
// altura e de volume.
static const tone_t TONES_FIND[] = {{2093, 130, 40}, {2637, 130, 40}, {2093, 130, 40}, {2637, 130, 520}};

static void show_find(void) {
  int left = (int)((find_until - now_ms() + 999) / 1000);
  ui_draw_find(fb, find_who, left < 0 ? 0 : left, anim_t());
  present(fb);
}

static void find_start(const char *who, int seconds) {
  strlcpy(find_who, who, sizeof find_who);
  find_until = now_ms() + (seconds > 0 && seconds < FIND_MAX_S ? seconds : FIND_MAX_S) * 1000LL;
  if (!finding) {
    finding = true;
    find_was_off = !screen_on;
    audio_stop();  // uma fala que toca cede
    audio_volume(100);
    LOGI(TAG, "procurando este Charm%s%s", who[0] ? " a pedido de " : "", who);
  }
  last_activity = now_ms();
  set_screen(true);  // acorda o painel (e o chip, se cochilava)
  display_backlight(100);
  show_find();
  link_find_status("ringing", NULL);
}

static void find_stop(find_end_t by) {
  if (!finding) return;
  static const char *const why[] = {"touch", "button", "timeout", "app"};
  finding = false;
  audio_stop();
  audio_volume(settings.volume);
  LOGI(TAG, "parou de procurar: %s", why[by]);
  // O app já sabe quando foi ele que parou; nos outros casos conta, e sem conexão conta ao voltar.
  if (by != FIND_APP && !link_find_status("stopped", why[by])) find_unreported = why[by];
  if (by == FIND_TOUCH || by == FIND_BUTTON) last_activity = now_ms();  // a pessoa achou: a tela segue o tempo normal
  else if (find_was_off) set_screen(false);  // ninguém olhando: não gasta bateria com a tela acesa
  if (screen_on) display_backlight(settings.brightness);
  if (reply_open) show_reply();
  else {
    open_next_reply();  // o que chegou durante a procura
    if (!reply_open) show_home();
  }
}

static void find_tick(void) {
  if (!finding) return;
  if (now_ms() >= find_until) return find_stop(FIND_TIMEOUT);
  if (!audio_playing()) tones_play(TONES_FIND, 4, 30000);
}

#define POWER_EVERY_MS 5000
#define CHARGING_SCREEN_MS 4000
static int64_t charging_until;  // a tela cheia de carregamento, ao ligar no USB
static char charging_line[64];

// Lê a energia e reage às mudanças: ligou ou tirou do USB, encheu, ficou fraca, acabou.
static void power_tick(void) {
  static int64_t last;
  static power_t was;
  static bool first = true, full_told;
  static int low_spent = 101;  // o nível de aviso mais baixo já dado nesta descarga
  static int empty_reads, idle_reads;
  if (now_ms() - last < POWER_EVERY_MS) return;
  last = now_ms();
  power_update();
  power_t p = power_get();
  if (first) {
    first = false;
    was = p;
    return;
  }
  if (call_on) {  // na ligação, só a leitura (e o registro por minuto): os avisos esperam a ligação acabar
    was.mv = p.mv, was.percent = p.percent;
    return;
  }
  if (p.usb && !was.usb) {  // ligou no USB
    full_told = false;
    idle_reads = 0;
    snprintf(charging_line, sizeof charging_line, p.battery ? "Carregando" : "Ligado no USB, sem bateria");
    charging_until = now_ms() + CHARGING_SCREEN_MS;
    set_screen(true);
    last_activity = now_ms();
    cue(SND_APPROVED);  // ligou: um acorde curto
  } else if (!p.usb && was.usb && p.battery) {  // tirou do USB
    char line[64];
    snprintf(line, sizeof line, "Na bateria · %u%%", p.percent);
    if (!reply_open) show_note(line, false, 3000);
  }
  // Cheia: o carregador parou de carregar por 3 leituras seguidas com o USB ainda ligado.
  bool stopped = p.usb && !p.charging && (was.charging || idle_reads > 0);
  idle_reads = stopped ? idle_reads + 1 : 0;
  if (p.battery && p.usb && !full_told && idle_reads >= 3) {
    full_told = true;
    if (!reply_open) show_note("Bateria cheia · pode tirar do USB", false, 5000);
    cue(SND_DONE);
  }
  if (p.battery && !p.usb) {
    // Bateria fraca: avisa em 20% e em 10%, uma vez cada, com a tela acesa e um som próprio.
    static const int LEVELS[] = {20, 10};
    for (int i = 0; i < 2; i++)
      if (p.percent <= LEVELS[i] && low_spent > LEVELS[i]) {
        low_spent = LEVELS[i];
        char line[80];
        snprintf(line, sizeof line, "Bateria fraca · %u%% · ligue no USB", p.percent);
        set_screen(true);
        if (!reply_open) show_note(line, true, 8000);
        cue(SND_ATTENTION);
      }
    // Acabando: abaixo de 3,35 V por três leituras seguidas, desliga antes de a placa apagar sozinha.
    empty_reads = p.mv < 3350 ? empty_reads + 1 : 0;
    if (empty_reads >= 3) power_off("Bateria acabou · ligue no USB");
  } else {
    empty_reads = 0;
    if (p.percent >= low_spent + 5) low_spent = 101;  // carregou: os avisos valem de novo
  }
  was = p;
}

// O que a barra de status mostra agora.
static void update_status(void) {
  ui_status_t st = {0};
  time_t now = time(NULL);
  struct tm tm;
  localtime_r(&now, &tm);
  if (tm.tm_year + 1900 >= 2025) strftime(st.clock, sizeof st.clock, "%H:%M", &tm);
  wifi_status_t w = wifi_status();
  if (w.state != WIFI_CONNECTED) st.wifi_bars = -1;
  else {
    int r = wifi_rssi();
    st.wifi_bars = r >= -55 ? 4 : r >= -65 ? 3 : r >= -75 ? 2 : 1;
  }
  st.server = link_online();
  st.muted = settings.volume == 0;
  st.update = update_pending() != NULL;
  st.power = power_get();
  st.t = anim_t();
  ui_set_status(&st);
}

// Enquanto fala, a página acompanha a fala (a parte do texto já dita). A tela não fecha sozinha: no fim fica na
// última página, e a pessoa volta e avança quanto quiser; PWR fecha.
static void reply_follow_tick(void) {
  if (!reply_open || !reply_follow || reply_pages <= 1) return;
  if (!audio_playing()) {
    reply_follow = false;
    return;
  }
  int page = (int)(audio_play_progress() * reply_pages);
  if (page >= reply_pages) page = reply_pages - 1;
  if (page > reply_page) {
    reply_page = page;
    show_reply();
  }
}

// ---- Atualização (Ajustes > Atualizar) ----

static void update_progress(int pct) {
  char line[48];
  snprintf(line, sizeof line, "Baixando · %d%% · não desligue", pct);
  ui_draw_message(fb, "Atualizando", line);
  fill_round_bar(fb, pct);
  present(fb);
}

// Pela tela de Ajustes (`from_app` false) o Charm pergunta e espera o BOOT. Pelo botão Atualizar do app a pessoa já
// confirmou lá: o Charm mostra o que faz e diz ao app como foi (link_update_status).
static void update_flow(bool from_app) {
  char why[96] = "";
  update_info_t info;
  if (from_app && (talking_now || mood == MOOD_SENDING || audio_playing())) {
    link_update_status("busy", "O Charm está numa conversa · tente quando ela acabar");
    return;
  }
  if (from_app && !screen_on) set_screen(true);
  ui_draw_message(fb, "Procurando atualização", "Perguntando ao agentes.chat");
  present(fb);
  update_check_t r = wifi_status().state == WIFI_CONNECTED ? update_check(&info, why, sizeof why) : UPDATE_ERROR;
  if (wifi_status().state != WIFI_CONNECTED) snprintf(why, sizeof why, "Sem Wi-Fi");
  if (r != UPDATE_AVAILABLE) {
    if (from_app) link_update_status("failed", r == UPDATE_NONE ? "Já está na versão mais nova" : why);
    ui_draw_message(fb, r == UPDATE_NONE ? "Está em dia" : "Não deu para procurar",
                    r == UPDATE_NONE ? "Versão " CHARM_FIRMWARE " é a mais nova" : why);
    present(fb);
    os_delay_ms(2500);
    return;
  }
  power_t p = power_get();
  if (p.battery && !p.usb && p.percent < 30) {
    if (from_app) link_update_status("failed", "Bateria abaixo de 30% · ligue no USB e tente de novo");
    ui_draw_message(fb, "Bateria baixa para atualizar", "Ligue no USB e tente de novo");
    present(fb);
    os_delay_ms(3000);
    return;
  }
  char title[48], detail[200];
  if (from_app) {
    snprintf(title, sizeof title, "Atualizando para %s", info.version);
    ui_draw_message(fb, title, "Pedido pelo app · não desligue");
    present(fb);
    link_update_status("installing", info.version);
    os_delay_ms(1500);
  }
  snprintf(title, sizeof title, "Atualizar para %s?", info.version);
  snprintf(detail, sizeof detail, "%s",
           info.notes[0] ? info.notes : board()->pwr ? "BOOT atualiza · PWR cancela" : "Toque atualiza · deslize p/ cancelar");
  if (!from_app) {
    ui_draw_update_offer(fb, title, detail, CHARM_FIRMWARE);
    present(fb);
  }
  // Atualiza com BOOT ou um toque; cancela com PWR, PLUS ou deslizando. Sem resposta em 30 s, não atualiza.
  for (int64_t until = now_ms() + 30000; !from_app;) {
    if (now_ms() >= until) return;
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 500)) continue;
    if (g == TOUCH_TAP) break;
    if (g == TOUCH_DOWN || g == TOUCH_RIGHT || g == TOUCH_LEFT || g == TOUCH_UP) return;
    if (g != TOUCH_NONE || !e.pressed) continue;
    if (e.button == BTN_PWR || e.button == BTN_PLUS) return;
    if (e.button == BTN_BOOT) break;
  }
  link_stop();
  audio_stop();
  update_progress(0);
  if (!update_apply(&info, update_progress, why, sizeof why)) {
    LOGW(TAG, "atualização falhou: %s", why);
    if (from_app) strlcpy(update_failed, why, sizeof update_failed);  // vai ao app quando reconectar
    ui_draw_message(fb, "A atualização não foi", why);
    present(fb);
    os_delay_ms(4000);
    link_start();
  }
}

// ---- Diagnóstico de energia ----
// A cada minuto o Charm manda ao servidor (só números): bateria, sinal, CPU, quadros desenhados e quanto tempo a
// tela ficou acesa. Com isso dá para ver o que gasta bateria sem cabo.
static int stat_frames;
static int64_t stat_frame_us;
static int stat_sent;  // quadros que foram de fato para o painel (os iguais ao anterior não vão)
static int64_t stat_px;  // pixels enviados ao painel pela animação (só os retângulos que mudaram)

// A animação envia só o retângulo que mudou desde o último quadro, nas linhas y0..y1-1 (piscar: só os olhos; nada
// mudou: nada). A cópia do que o painel mostra perde a validade quando a tela inteira é enviada de novo.
void flush_changed(int y0, int y1) {
  static uint16_t *shown;
  static uint32_t shown_gen = UINT32_MAX;
  const int W = screen()->w;
  if (!shown) shown = os_big_alloc((size_t)W * screen()->h * sizeof(uint16_t));
  const size_t row = W * sizeof(uint16_t);
  if (!shown || shown_gen != display_generation()) {
    display_flush_rect(fb, 0, y0, W, y1);
    stat_sent++, stat_px += (y1 - y0) * W;
    if (shown) {
      memcpy(shown + y0 * W, fb + y0 * W, (y1 - y0) * row);
      shown_gen = display_generation();
    }
    return;
  }
  int a = y0, b = y1 - 1;
  while (a <= b && !memcmp(fb + a * W, shown + a * W, row)) a++;
  if (a > b) return;  // igual ao que já está na tela
  while (b > a && !memcmp(fb + b * W, shown + b * W, row)) b--;
  // As colunas: da primeira à última que mudou, em qualquer das linhas.
  int left = W, right = -1;
  for (int y = a; y <= b; y++) {
    const uint16_t *now = fb + y * W, *was = shown + y * W;
    int l = 0, r = W - 1;
    while (l < W && now[l] == was[l]) l++;
    if (l == W) continue;  // linha igual
    while (r > l && now[r] == was[r]) r--;
    if (l < left) left = l;
    if (r > right) right = r;
  }
  display_flush_rect(fb, left, a, right + 1, b + 1);
  for (int y = a; y <= b; y++) memcpy(shown + y * W + left, fb + y * W + left, (right + 1 - left) * sizeof(uint16_t));
  stat_sent++, stat_px += (b + 1 - a) * (right + 1 - left);
}

static void stats_tick(void) {
  static int64_t last, screen_ms, last_check;
  int64_t t = now_ms();
  if (screen_on) screen_ms += t - (last_check ? last_check : t);
  last_check = t;
  if (t - last < 60000) return;
  int64_t span = last ? t - last : 60000;
  last = t;
  int cpu = os_cpu_percent();
  power_t p = power_get();
  int values[] = {p.mv, p.percent, p.charging, p.usb, wifi_rssi(), cpu,
                  (int)(stat_frames * 1000LL / span), stat_frames ? (int)(stat_frame_us / stat_frames / 1000) : 0,
                  screen_on, (int)(screen_ms / 1000), (int)(os_us() / 1000000),
                  (int)os_free_internal_kb(), wifi_drops(), wifi_last_reason(),
                  link_drops(), (int)(doze_taken_ms() / 1000), (int)(stat_sent * 1000LL / span),
                  stat_frames ? (int)(stat_frame_us / stat_frames) : 0, (int)os_min_internal_kb(),
                  (int)os_largest_internal_kb(), (int)os_free_big_kb(), os_stack_left(NULL),
                  os_stack_left("atualizacao"), os_stack_left("tocador"), os_stack_left("wifi"), os_stack_left("fala"),
                  os_stack_left("websocket_task"), os_stack_left("print"), os_stack_left("buttons"),
                  os_stack_left("tiT"), os_stack_left("sys_evt"), os_stack_left("esp_timer"),
                  since_release(turn.sent), since_release(turn.heard), since_release(turn.text),
                  since_release(audio_first_sound_us() / 1000), (int)(stat_px / span)};
  static const char *const keys[] = {"mv",     "pct",  "chg",  "usb",   "rssi",  "cpu",    "fps",     "frameMs",
                                     "screen", "awakeS", "upS", "heap", "wDrops", "wReason", "wsDrops", "dozeS",
                                     "sentFps", "frameUs", "heapMin", "heapBig", "psram", "stMain",
                                     "stUpd", "stPlay", "stWifi", "stTalk", "stWs", "stShot",
                                     "stBtn", "stNet", "stEvt", "stTmr",
                                     "tSent", "tHeard", "tText", "tPlay", "sentKpx"};
  link_stats(values, keys, (int)(sizeof keys / sizeof keys[0]));
  LOGI(TAG, "energia: %d mV %d%%, cpu %d%%, %d quadros/s de %d ms (%d enviados, %d mil pixels/s), tela acesa %d s no "
       "minuto", p.mv, p.percent, cpu, values[6], values[7], values[16], values[36], values[9]);
  char stacks[224];
  os_stack_report(stacks, sizeof stacks);
  LOGI(TAG, "memória: RAM interna %d KB livres (mínimo %d, maior bloco %d), PSRAM %d KB; pilhas livres: %s", values[11],
       values[18], values[19], values[20], stacks);
  stat_frames = 0, stat_frame_us = 0, stat_sent = 0, stat_px = 0, screen_ms = 0;
}

// ---- Apps do Charm ----
// Relógio (com alarme), Cronômetro, Temporizador e Calorias. Os três primeiros contam no aparelho, sem rede
// (timers.c); o alarme e o fim do temporizador tocam de qualquer tela. O que vai para o agente usa a conversa de
// sempre: a fala marcada com o app, ou uma anotação escrita quando o servidor sabe ("note").

// Sem uso pelo tempo dos Ajustes: a tela de app fecha e a principal apaga como sempre.
bool screen_idle(void) { return settings.screen_s && now_ms() - last_activity > settings.screen_s * 1000LL; }

#define RING_MS 60000  // tocando sem ninguém parar: desiste depois de 1 minuto e avisa na tela
#define ALARM_MIN_VOLUME 60  // o alarme toca alto mesmo com o volume baixo nos Ajustes

static const tone_t TONES_ALARM[] = {{1760, 110, 50}, {1760, 110, 50}, {1760, 110, 50}, {1760, 110, 560}};

// Virar a tela para baixo enquanto algo toca: silencia. O detector avisa uma vez, depois de 1 s parado assim; um aviso
// nos primeiros 2 s depois de `since` é de um Charm que já estava virado quando começou a tocar, e não conta (senão o
// alarme de quem o deixou de bruços nunca tocaria). Os outros gestos da fila não valem aqui.
#define TURNED_GRACE_MS 2000
static bool turned_down(int64_t since) {
  gesture_t g;
  bool down = false;
  while (gestures_poll(&g))
    if (g == GESTURE_FACE_DOWN && now_ms() - since > TURNED_GRACE_MS) down = true;
  return down;
}

// Toca o alarme ou o fim do temporizador, com a tela acesa, até alguém tocar ou apertar algo (ou 1 minuto).
static void ring(icon_t icon, const char *title, const char *detail) {
  LOGI(TAG, "tocando: %s %s", title, detail);
  set_screen(true);
  display_backlight(settings.brightness);
  audio_stop();
  audio_volume(settings.volume > ALARM_MIN_VOLUME ? settings.volume : ALARM_MIN_VOLUME);
  int64_t start = now_ms();
  bool stopped = false;
  while (!stopped && now_ms() - start < RING_MS) {
    ui_draw_ringing(fb, icon, title, detail, (now_ms() - start) / 1000.0f);
    flush_changed(0, screen()->h);
    if (!audio_playing()) tones_play(TONES_ALARM, 4, 24000);
    button_event_t e;
    if (buttons_wait(&e, 60) && e.pressed) stopped = true;
    if (has_touch && touch_poll() != TOUCH_NONE) stopped = true;
    if (turned_down(start)) {
      LOGI(TAG, "%s: virado para baixo", title);
      stopped = true;
    }
  }
  audio_stop();
  audio_volume(settings.volume);
  last_activity = now_ms();
  LOGI(TAG, "%s: %s", title, stopped ? "parado" : "ninguém parou em 1 min");
  if (!stopped) {
    char line[64];
    snprintf(line, sizeof line, "%s às %s · ninguém parou", title, detail);
    ui_draw_message(fb, title, line);
    present(fb);
    os_delay_ms(3000);
  }
  while (has_touch && touch_down_now()) os_delay_ms(30);  // o dedo que parou não vira outro gesto
}


// ---- Lembretes ----
// Os que os agentes marcam ("me lembra às 15h de ligar pro médico"): guardados no Charm (reminders.c), tocam pelo
// relógio dele, com a tela do agente e do texto, até alguém escolher Ok ou Adiar 10 min (ou 1 minuto, e aí ficam
// perdidos, com o motivo na tela principal). A escolha vai ao servidor assim que houver conexão.

// A hora certa agora, em segundos desde 1970, ou 0 se o Charm ainda não pegou a hora pelo Wi-Fi (o relógio do chip
// recomeça em 1970 quando a energia é cortada).
int64_t wall_now(void) {
  time_t now = time(NULL);
  struct tm tm;
  localtime_r(&now, &tm);
  return tm.tm_year + 1900 >= 2025 ? (int64_t)now : 0;
}

static const char *reminder_why_key(uint8_t why) {
  switch (why) {
    case REM_WHY_OFF: return "off";
    case REM_WHY_LATE: return "late";
    case REM_WHY_UNANSWERED: return "unanswered";
    default: return NULL;
  }
}

static const char *reminder_why_text(uint8_t why) {
  switch (why) {
    case REM_WHY_OFF: return "O Charm estava desligado (ou sem hora certa) na hora";
    case REM_WHY_LATE: return "Chegou depois da hora: o Charm estava desligado ou sem conexão";
    case REM_WHY_UNANSWERED: return "Tocou 1 minuto e ninguém parou";
    default: return "";
  }
}

// O mesmo motivo, curto, para a tela onde o longo não cabe (a deitada).
static const char *reminder_why_short(uint8_t why) {
  switch (why) {
    case REM_WHY_OFF: return "O Charm estava desligado";
    case REM_WHY_LATE: return "Chegou tarde: Charm sem conexão";
    case REM_WHY_UNANSWERED: return "Tocou 1 min e ninguém parou";
    default: return "";
  }
}

// Conta ao servidor o que a pessoa fez (ou o que não tocou). Fica pendente até ele confirmar; sem conexão, vai na
// próxima (LINK_ONLINE). false se algo ficou sem enviar.
static bool reminders_report(void) {
  if (!link_server_has("reminder")) return false;
  for (int i = reminders_next_report(-1); i >= 0; i = reminders_next_report(i)) {
    const reminder_t *r = reminders_at(i);
    const char *answer = r->report == REM_REPORT_OK ? "ok" : r->report == REM_REPORT_SNOOZE ? "snooze" : "missed";
    int64_t at = r->report == REM_REPORT_SNOOZE ? r->at : 0;
    const char *why = r->report == REM_REPORT_MISSED ? reminder_why_key(r->why) : NULL;
    if (!link_reminder_answer(r->id, answer, at, why)) return false;
    LOGI(TAG, "lembrete \"%s\": %s, avisado ao servidor", r->text, answer);
  }
  return true;
}

static int reminder_find(const char *id) {
  for (int i = 0; i < reminders_count(); i++)
    if (strcmp(reminders_at(i)->id, id) == 0) return i;
  return -1;
}

// Quem marcou: o agente da lista, se o Charm o conhece agora; senão como ele era quando o lembrete chegou.
static void reminder_agent(const reminder_t *r, agent_t *out) {
  int i = link_agent_index(r->agent);
  if (i >= 0) {
    *out = agents[i];
    return;
  }
  *out = PLACEHOLDER;
  if (r->agent_name[0]) strlcpy(out->name, r->agent_name, sizeof out->name);
  if (r->color[0]) strlcpy(out->color, r->color, sizeof out->color);
  if (r->eyes[0]) strlcpy(out->eyes, r->eyes, sizeof out->eyes);
  if (r->accessory[0]) strlcpy(out->accessory, r->accessory, sizeof out->accessory);
  out->top = r->top, out->bottom = r->bottom;
}

typedef enum { REM_CHOSE_NONE, REM_CHOSE_SNOOZE, REM_CHOSE_OK, REM_CHOSE_CLOSE } reminder_choice_t;

// A tela de um lembrete: tocando (`ringing`, na hora) ou aberto pela pessoa (um perdido). Ok some com ele; Adiar
// toca de novo em 10 min; fechar (PWR, deslizar para baixo) depois de tocar conta como visto (Ok) e, num perdido, só
// fecha. Tocando 1 minuto sem ninguém, fica perdido.
static void reminder_screen(const char *id_in, bool ringing) {
  char id[sizeof ((reminder_t *)0)->id];
  strlcpy(id, id_in, sizeof id);  // a lista muda de ordem ao adiar
  int i = reminder_find(id);
  if (i < 0) return;
  LOGI(TAG, "lembrete %s: %s", ringing ? "tocando" : "aberto", reminders_at(i)->text);
  set_screen(true);
  display_backlight(settings.brightness);
  last_activity = now_ms();
  bool sounding = ringing;
  if (sounding) {
    audio_stop();
    audio_volume(settings.volume > ALARM_MIN_VOLUME ? settings.volume : ALARM_MIN_VOLUME);
  }
  const char *hint = board()->plus ? "BOOT Ok · PLUS adia · PWR fecha" : "Toque num botão · deslize p/ baixo fecha";
  const char *hint_short = board()->plus ? NULL : "Toque num botão · p/ baixo fecha";
  int64_t start = now_ms();
  reminder_choice_t chose = REM_CHOSE_NONE;
  bool unanswered = false;
  motion_next(MOTION_FROM_BOTTOM);
  bool first = true;
  while (chose == REM_CHOSE_NONE) {
    if ((i = reminder_find(id)) < 0) break;  // cancelado enquanto estava na tela
    const reminder_t *r = reminders_at(i);
    agent_t who;
    reminder_agent(r, &who);
    char when[32];
    int64_t wall = wall_now();
    reminder_label(r, wall, when, sizeof when);
    ui_reminder_t v = {.who = &who,
                       .when = when,
                       .place = r->place ? place_label((place_t)r->place) : NULL,
                       .text = r->text,
                       .why = reminder_why_text(r->why),
                       .why_short = reminder_why_short(r->why),
                       .hint = hint,
                       .hint_short = hint_short,
                       .missed = r->state == REM_MISSED,
                       .ringing = sounding,
                       .t = (now_ms() - start) / 1000.0f,
                       .focus = board()->plus ? 1 : -1};
    app_buttons_t bs;
    ui_draw_reminder(fb, &v, &bs);
    if (first) present(fb);
    else flush_changed(0, screen()->h);
    first = false;
    if (sounding && !audio_playing()) tones_play(TONES_ALARM, 4, 24000);
    if (sounding && now_ms() - start >= RING_MS) {
      unanswered = true;
      break;
    }
    if (!sounding && screen_idle()) {
      chose = REM_CHOSE_CLOSE;
      break;
    }
    if (sounding && turned_down(start)) {  // virado para baixo: só cala, a escolha fica para quando desvirar
      LOGI(TAG, "lembrete: virado para baixo, calado");
      sounding = false;
      audio_stop();
    }
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, sounding ? 60 : 500)) continue;
    bool pressed = g == TOUCH_NONE && e.pressed;
    int hit = tapped(g, &bs);
    if (hit == 0 || (pressed && e.button == BTN_PLUS)) chose = REM_CHOSE_SNOOZE;
    else if (hit == 1 || (pressed && e.button == BTN_BOOT)) chose = REM_CHOSE_OK;
    else if (sounding && (pressed || (g != TOUCH_NONE && g != TOUCH_HOLD))) {
      sounding = false;  // o primeiro toque fora dos botões só cala: a escolha fica na tela
      audio_stop();
    } else if (g == TOUCH_DOWN || (pressed && e.button == BTN_PWR)) {
      chose = REM_CHOSE_CLOSE;
    }
  }
  audio_stop();
  if (ringing) audio_volume(settings.volume);
  last_activity = now_ms();
  if ((i = reminder_find(id)) < 0) {
    show_note("O lembrete foi cancelado", false, 3000);
    return;
  }
  const char *status = NULL, *status_short = NULL;
  bool warn = false;
  if (unanswered) {
    reminders_unanswered(id);
    LOGI(TAG, "lembrete: ninguém parou em 1 min");
  } else if (chose == REM_CHOSE_SNOOZE && !wall_now()) {
    status = "Sem hora certa: não dá para adiar";
    warn = true;
  } else if (chose == REM_CHOSE_SNOOZE) {
    reminders_snooze(id, wall_now());
    status = "Adiado: toca de novo em 10 min";
  } else if (chose == REM_CHOSE_OK || (chose == REM_CHOSE_CLOSE && ringing)) {
    reminders_ok(id);
    status = "Ok";
  }
  if (!unanswered && !status) return;  // fechou um perdido: segue esperando a pessoa
  bool sent = reminders_report();
  if (!unanswered && !warn) {
    status = sent ? (chose == REM_CHOSE_SNOOZE ? "Adiado 10 min · o agente fica sabendo" : "Ok · o agente fica sabendo")
                  : (chose == REM_CHOSE_SNOOZE ? "Adiado 10 min · sem conexão: o agente fica sabendo ao voltar"
                                               : "Ok · sem conexão: o agente fica sabendo ao voltar");
    status_short = sent ? (chose == REM_CHOSE_SNOOZE ? "Adiado 10 min · agente avisado" : "Ok · agente avisado")
                        : (chose == REM_CHOSE_SNOOZE ? "Adiado · sem conexão, avisa depois"
                                                     : "Ok · sem conexão, avisa depois");
    warn = !sent;
  }
  // A última tela: o que aconteceu com a escolha (ou o motivo do perdido), por um instante.
  if ((i = reminder_find(id)) >= 0) {
    const reminder_t *r = reminders_at(i);
    agent_t who;
    reminder_agent(r, &who);
    char when[32];
    if (r->place) reminder_label(r, wall_now(), when, sizeof when);
    else reminder_when(r->set_at, wall_now() ? wall_now() : r->set_at, when, sizeof when);
    ui_reminder_t v = {.who = &who, .when = when, .place = r->place ? place_label((place_t)r->place) : NULL,
                       .text = r->text, .why = reminder_why_text(r->why),
                       .why_short = reminder_why_short(r->why), .status = unanswered ? NULL : status,
                       .status_short = unanswered ? NULL : status_short, .warn = warn, .hint = "",
                       .missed = r->state == REM_MISSED, .focus = -1};
    app_buttons_t bs;
    ui_draw_reminder(fb, &v, &bs);
    present(fb);
    os_delay_ms(unanswered ? 3000 : 1500);
  }
  while (has_touch && touch_down_now()) os_delay_ms(30);  // o dedo que escolheu não vira outro gesto
}

// Um frame `reminder` do servidor.
static void reminder_event(const link_reminder_t *m) {
  if (!m) return;
  if (m->op == LINK_REM_SYNC_IDS) {
    reminders_sync(m->ids, m->id_count);
  } else if (m->op == LINK_REM_CANCEL) {
    if (reminders_cancel(m->id)) LOGI(TAG, "lembrete %s: cancelado pelo servidor", m->id);
  } else {
    reminder_t r = {0};
    strlcpy(r.id, m->id, sizeof r.id);
    strlcpy(r.agent, m->agent, sizeof r.agent);
    strlcpy(r.agent_name, m->agent_name, sizeof r.agent_name);
    strlcpy(r.text, m->text, sizeof r.text);
    r.at = r.set_at = m->at;
    r.place = m->place;
    int a = link_agent_index(m->agent);
    if (a >= 0) {  // a aparência de agora, para a tela sem a lista (o Charm ligou sem conexão)
      strlcpy(r.agent_name, agents[a].name, sizeof r.agent_name);
      strlcpy(r.color, agents[a].color, sizeof r.color);
      strlcpy(r.eyes, agents[a].eyes, sizeof r.eyes);
      strlcpy(r.accessory, agents[a].accessory, sizeof r.accessory);
      r.top = agents[a].top, r.bottom = agents[a].bottom;
    }
    reminder_why_t missed = strcmp(m->missed, "off") == 0          ? REM_WHY_OFF
                            : strcmp(m->missed, "late") == 0       ? REM_WHY_LATE
                            : strcmp(m->missed, "unanswered") == 0 ? REM_WHY_UNANSWERED
                                                                   : REM_WHY_NONE;
    char when[32];
    int64_t wall = wall_now();
    reminder_label(&r, wall, when, sizeof when);
    switch (reminders_set(&r, missed, wall)) {
      case REM_SET_ADDED: LOGI(TAG, "lembrete de %s para %s: %s", r.agent_name, when, r.text); break;
      case REM_SET_UPDATED: LOGI(TAG, "lembrete mudado, %s: %s", when, r.text); break;
      case REM_SET_CONFIRMED: LOGI(TAG, "lembrete \"%s\": o servidor confirmou", r.text); break;
      case REM_SET_KEPT: LOGI(TAG, "lembrete \"%s\": vale a escolha feita aqui (ainda não chegou ao servidor)", r.text); break;
      case REM_SET_LATE:
        LOGI(TAG, "lembrete \"%s\" chegou depois da hora (%s): perdido", r.text, when);
        reminders_report();
        break;
      case REM_SET_FULL:
        show_note("Lembrete não coube: já há 8 guardados · fica no servidor", true, 5000);
        break;
    }
  }
  if (screen_on && !reply_open && mood != MOOD_NOTE) show_home();
}

// Os avisos do app Lembretes: o que impede um lembrete de tocar (ou de chegar), do mais grave ao menos.
static const char *reminders_warning(void) {
  if (!wall_now()) return "Sem hora certa: tocam depois que o Charm pegar a hora pelo Wi-Fi";
  if (link_online() && !link_server_has("reminder")) return "Este servidor ainda não manda lembretes · atualize o agentes.chat";
  power_t p = power_get();
  if (settings.power_s && p.battery && !p.usb) return "Desligar sozinho está ligado: desligado, o Charm não toca";
  if (!link_online()) return "Sem conexão: os guardados tocam assim mesmo";
  return "";
}

// O app Lembretes: a lista do que está guardado no Charm, para conferir (e abrir um perdido).
static void reminders_app(void) {
  const char *hint = board()->plus ? "PLUS rola · BOOT abre · PWR volta" : "Toque abre · deslize p/ baixo volta";
  int first = 0;
  for (;;) {
    // Na PSRAM: a lista só existe com o app aberto, e a RAM interna fica para o Wi-Fi e o áudio.
    BIG_STATIC static ui_reminder_row_t rows[REMINDERS_MAX];
    BIG_STATIC static char whens[REMINDERS_MAX][32], whos[REMINDERS_MAX][40];
    BIG_STATIC static int index_of[REMINDERS_MAX];
    int n = 0;
    int64_t wall = wall_now();
    for (int i = 0; i < reminders_count(); i++) {
      const reminder_t *r = reminders_at(i);
      if (r->state == REM_DONE) continue;
      agent_t who;
      reminder_agent(r, &who);
      reminder_label(r, wall, whens[n], sizeof whens[n]);
      strlcpy(whos[n], who.name, sizeof whos[n]);
      rows[n] = (ui_reminder_row_t){.when = whens[n], .who = whos[n], .text = r->text, .missed = r->state == REM_MISSED};
      index_of[n++] = i;
    }
    if (first >= n) first = n ? n - 1 : 0;
    int shown;
    ui_draw_reminder_list(fb, rows, n, REMINDERS_MAX, first, reminders_warning(), hint, &shown);
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 5000)) {
      if (screen_idle()) break;
      continue;
    }
    bool pressed = g == TOUCH_NONE && e.pressed;
    if (app_back(&e, g)) break;
    int open = -1;
    if (g == TOUCH_TAP) {
      int x, y;
      touch_where(&x, &y);
      open = ui_reminder_list_hit(x, y);
    } else if (pressed && e.button == BTN_BOOT) {
      open = n ? first : -1;
    } else if (g == TOUCH_UP || g == TOUCH_LEFT || (pressed && e.button == BTN_PLUS)) {
      first = n && first + 1 < n ? first + 1 : 0;  // o dedo sobe a lista: os de baixo aparecem
    }
    if (open >= 0 && open < n) {
      motion_next(MOTION_FROM_RIGHT);
      reminder_screen(reminders_at(index_of[open])->id, false);
      motion_next(MOTION_FROM_LEFT);
    }
  }
}

// O fuso do relógio, dos apps e dos lembretes: o do workspace (ou o da pessoa nele), que o servidor manda no `ready`,
// guardado para a próxima partida sem conexão. Sem fuso do servidor (um servidor antigo), o horário de Brasília.
#define TZ_DEFAULT_ZONE "America/Sao_Paulo"
#define TZ_DEFAULT_POSIX "<-03>3"
BIG_STATIC static struct {
  char zone[48], posix[48];
} tz;

static void apply_tz(const char *zone, const char *posix, bool save) {
  bool same = strcmp(tz.zone, zone) == 0 && strcmp(tz.posix, posix) == 0;
  strlcpy(tz.zone, zone, sizeof tz.zone);
  strlcpy(tz.posix, posix, sizeof tz.posix);
  setenv("TZ", tz.posix, 1);
  tzset();
  if (same) return;
  LOGI(TAG, "fuso: %s (%s)", tz.zone, tz.posix);
  if (save) kv_set_blob("gadget", "tz", &tz, sizeof tz);
}

static void tz_boot(void) {
  size_t len = sizeof tz;
  if (!kv_get_blob("gadget", "tz", &tz, &len) || len != sizeof tz || !tz.posix[0] || !memchr(tz.posix, 0, sizeof tz.posix) ||
      !memchr(tz.zone, 0, sizeof tz.zone)) {
    memset(&tz, 0, sizeof tz);
  }
  char zone[48], posix[48];
  strlcpy(zone, tz.posix[0] ? tz.zone : TZ_DEFAULT_ZONE, sizeof zone);
  strlcpy(posix, tz.posix[0] ? tz.posix : TZ_DEFAULT_POSIX, sizeof posix);
  memset(&tz, 0, sizeof tz);  // para o log dizer qual vale
  apply_tz(zone, posix, false);
}

static void tz_online(void) {
  char zone[48], posix[48];
  if (link_server_tz(zone, sizeof zone, posix, sizeof posix)) apply_tz(zone, posix, true);
  else {
    if (strcmp(tz.posix, TZ_DEFAULT_POSIX) != 0) LOGI(TAG, "o servidor não manda o fuso: horário de Brasília");
    apply_tz(TZ_DEFAULT_ZONE, TZ_DEFAULT_POSIX, true);
  }
}

// A tela do alarme assume os botões e o áudio. Nunca deixe um microfone aberto atrás dela.
static void before_ringing(void) {
  if (!call_on) return;
  audio_stop();
  call_audio_close();
  link_call_end("alarm");
}

// O alarme e o fim do temporizador. true: tocou e a tela de quem chamou precisa ser desenhada de novo.
static bool clocks_tick(void) {
  static bool busy;
  static int64_t checked;
  if (busy || finding || now_ms() - checked < 500) return false;
  checked = now_ms();
  busy = true;
  if (!talking_now && !call_on) capture_tick();  // nas outras telas a caixa também anda
  bool rang = false;
  if (countdown_fired(now_ms())) {
    before_ringing();
    char set[16];
    format_duration(countdown.set_s * 1000LL, false, set, sizeof set);
    ring(ICON_TIMER, "Temporizador", set);
    rang = true;
  }
  // Os timers com nome das telas dos agentes: cada um toca com o nome dele.
  for (int k; (k = named_timer_fired(now_ms())) >= 0;) {
    before_ringing();
    char set[16];
    format_duration(named_timers[k].set_s * 1000LL, false, set, sizeof set);
    ring(ICON_TIMER, named_timers[k].label, set);
    rang = true;
  }
  time_t now = time(NULL);
  struct tm tm;
  localtime_r(&now, &tm);
  if (tm.tm_year + 1900 >= 2025 && alarm_due(settings.alarm_on, settings.alarm_hour, settings.alarm_minute, &tm)) {
    before_ringing();
    char at[8];
    snprintf(at, sizeof at, "%02d:%02d", settings.alarm_hour, settings.alarm_minute);
    ring(ICON_CLOCK, "Alarme", at);
    rang = true;
  }
  // Os avisos, os lugares e a primeira tela do dia (avisos.c): um aviso espera a ligação, a fala e a resposta aberta.
  bool can_show = !call_on && !talking_now && !reply_open && mood != MOOD_LISTEN && mood != MOOD_SENDING;
  if (avisos_tick(screen_on, can_show)) rang = true;
  // Os lembretes: na primeira vez que o relógio fica certo, os que passaram com o Charm desligado viram perdidos;
  // depois, o primeiro que chegou à hora (ou ao lugar) toca.
  static bool clock_seen;
  int64_t wall = wall_now();
  if (wall && !clock_seen) {
    clock_seen = true;
    int lost = reminders_clock_known(wall);
    if (lost) {
      LOGI(TAG, "%d lembrete(s) passaram com o Charm desligado", lost);
      reminders_report();
    }
  }
  int due = reminders_due(wall);
  if (due >= 0) {
    before_ringing();
    reminder_screen(reminders_at(due)->id, true);
    rang = true;
  }
  busy = false;
  return rang;
}

// Voltar de um app: PWR, ou deslizar para baixo ou para a direita.
bool app_back(const button_event_t *e, touch_gesture_t g) {
  return g == TOUCH_DOWN || g == TOUCH_RIGHT || (g == TOUCH_NONE && e->pressed && e->button == BTN_PWR);
}

static bool pressed_button(const button_event_t *e, touch_gesture_t g, button_t b) {
  return g == TOUCH_NONE && e->pressed && e->button == b;
}

// O botão de tela tocado (TOUCH_TAP), ou -1.
int tapped(touch_gesture_t g, const app_buttons_t *bs) {
  if (g != TOUCH_TAP) return -1;
  int x, y;
  touch_where(&x, &y);
  return app_button_hit(bs, x, y);
}

static void alarm_edit(void) {
  int field = board()->plus ? 0 : -1;
  const char *hint = board()->plus ? "PLUS muda · BOOT segue · PWR salva" : "Toque em + e - · deslize p/ baixo salva";
  app_buttons_t bs;
  for (;;) {
    ui_draw_alarm_edit(fb, settings.alarm_hour, settings.alarm_minute, settings.alarm_on, field, hint, &bs);
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 1000)) {
      if (screen_idle()) break;
      continue;
    }
    if (app_back(&e, g)) break;
    int hour = settings.alarm_hour, minute = settings.alarm_minute;
    int hit = tapped(g, &bs);  // 0 hora+, 1 hora−, 2 min+, 3 min−
    if (pressed_button(&e, g, BTN_PLUS)) hit = field == 0 ? 0 : field == 1 ? 2 : -1;
    if (hit == 0 || hit == 1) hour = (hour + (hit == 0 ? 1 : 23)) % 24;
    if (hit == 2 || hit == 3) minute = (minute + (hit == 2 ? 5 : 55)) % 60;  // de 5 em 5 minutos
    if (hit >= 0) settings.alarm_on = 1;  // mudou a hora: é para tocar
    int x = 0, y = 0;
    if (g == TOUCH_TAP) touch_where(&x, &y);
    if ((g == TOUCH_TAP && ui_alarm_toggle_hit(x, y)) || (field == 2 && pressed_button(&e, g, BTN_PLUS)))
      settings.alarm_on = !settings.alarm_on;
    if (pressed_button(&e, g, BTN_BOOT)) {
      if (field < 0 || field == 2) break;  // no último campo, BOOT salva
      field++;
    }
    settings.alarm_hour = (uint8_t)hour;
    settings.alarm_minute = (uint8_t)minute;
  }
  settings_save();
  LOGI(TAG, "alarme %02d:%02d %s", settings.alarm_hour, settings.alarm_minute, settings.alarm_on ? "ligado" : "desligado");
}

static void clock_app(void) {
  const char *hint = board()->plus ? "BOOT muda o alarme · PWR volta" : "Toque no alarme · deslize p/ baixo volta";
  app_buttons_t bs;
  for (;;) {
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    bool known = tm.tm_year + 1900 >= 2025;
    char clock[8] = "", date[48] = "", alarm[48];
    const char *warn = "";
    if (known) {
      strftime(clock, sizeof clock, "%H:%M", &tm);
      snprintf(date, sizeof date, "%s, %d de %s", DAYS[tm.tm_wday], tm.tm_mday, MONTHS[tm.tm_mon]);
    } else {
      warn = wifi_status().state == WIFI_CONNECTED ? "Acertando a hora pela internet…"
                                                   : "Sem hora certa · conecte o Wi-Fi para acertar o relógio";
    }
    if (!settings.alarm_on) {
      snprintf(alarm, sizeof alarm, "Desligado");
    } else if (known) {
      int m = alarm_minutes_until(settings.alarm_hour, settings.alarm_minute, &tm);
      snprintf(alarm, sizeof alarm, "%02d:%02d · em %d h %02d min", settings.alarm_hour, settings.alarm_minute, m / 60,
               m % 60);
    } else {
      snprintf(alarm, sizeof alarm, "%02d:%02d", settings.alarm_hour, settings.alarm_minute);
    }
    // Desligado, o Charm não toca: diz o porquê e onde mudar.
    if (known && settings.alarm_on && settings.power_s && power_get().battery)
      warn = "Na bateria o Charm desliga sozinho e não toca · Ajustes › Desligar sozinho: Nunca";
    ui_draw_clock_app(fb, clock, date, alarm, warn, board()->plus ? 0 : -1, hint, &bs);
    flush_changed(0, screen()->h);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 1000)) {
      if (screen_idle()) break;
      continue;
    }
    if (app_back(&e, g)) break;
    if (tapped(g, &bs) == 0 || pressed_button(&e, g, BTN_BOOT)) alarm_edit();
  }
}

// Anotar o tempo do cronômetro na conversa com o agente escolhido. Devolve true se a pessoa foi falar (a resposta
// chega na tela principal) e o app deve fechar; `note`/`warn`: o que mostrar no cronômetro.
static bool stopwatch_note(const char *text, char *note, size_t size, bool *warn) {
  const char *who = agent_count ? agents[current].name : "o agente";
  if (talk_blocker()) {
    snprintf(note, size, "%s · o tempo fica aqui", talk_blocker());
    *warn = true;
    return false;
  }
  if (link_note("cronometro", text)) {
    // Ainda não está na conversa: o servidor confirma (ou diz por que não deu) e isso aparece na tela principal, junto
    // com a resposta do agente.
    LOGI(TAG, "anotação enviada para %s: %s", who, text);
    snprintf(note, size, "Enviado a %s · veja na tela principal", who);
    *warn = false;
    return false;
  }
  // Um servidor que ainda não recebe anotações: a pessoa diz o tempo, e a fala vai marcada como do cronômetro.
  char why[128];
  snprintf(why, sizeof why, "Este servidor ainda não recebe anotações do Charm. Fale o tempo para %s.", who);
  const char *hint = has_touch ? "Segure BOOT ou o dedo e fale · deslize p/ baixo volta" : "Segure BOOT e fale · PWR volta";
  LOGI(TAG, "anotação por voz: o servidor não tem \"note\"");
  for (;;) {
    ui_draw_say_instead(fb, "Anotar na conversa", why, text, hint);
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 1000)) {
      if (screen_idle()) return false;
      continue;
    }
    if (app_back(&e, g)) return false;
    if (pressed_button(&e, g, BTN_BOOT) || g == TOUCH_HOLD) {
      talk_by(g == TOUCH_HOLD, "cronometro");
      return true;
    }
  }
}

static bool stopwatch_app(void) {
  char note[96] = "";
  bool note_warn = false;
  int focus = 0;
  app_buttons_t bs;
  for (;;) {
    int64_t now = now_ms(), total = stopwatch_total(now);
    bool idle = !stopwatch.running && total == 0;
    char elapsed[16], lap_text[3][48];
    const char *laps[3];
    format_duration(total, true, elapsed, sizeof elapsed);
    int shown = stopwatch.laps < 3 ? stopwatch.laps : 3;
    for (int i = 0; i < shown; i++) {
      char at[16], split[16];
      int64_t before = i + 1 < stopwatch.laps && i + 1 < STOPWATCH_LAPS ? stopwatch.lap_at[i + 1] : 0;
      format_duration(stopwatch.lap_at[i], true, at, sizeof at);
      format_duration(stopwatch.lap_at[i] - before, true, split, sizeof split);
      snprintf(lap_text[i], sizeof lap_text[i], "Volta %d · %s · +%s", stopwatch.laps - i, at, split);
      laps[i] = lap_text[i];
    }
    static const char *const IDLE[] = {"Iniciar"}, *const RUNNING[] = {"Pausar", "Volta"},
                             *const PAUSED[] = {"Continuar", "Zerar", "Anotar na conversa"};
    const char *const *labels = idle ? IDLE : stopwatch.running ? RUNNING : PAUSED;
    int count = idle ? 1 : stopwatch.running ? 2 : 3;
    if (focus >= count) focus = 0;
    const char *hint = !board()->plus ? "BOOT inicia/pausa · deslize p/ baixo sai"
                       : idle              ? "BOOT inicia · PWR sai"
                       : stopwatch.running ? "BOOT pausa · PLUS marca · PWR sai"
                                           : "PLUS escolhe · BOOT ok · PWR sai";
    ui_draw_stopwatch(fb, elapsed, laps, shown, labels, count, board()->plus && !stopwatch.running ? focus : -1, note,
                      note_warn, hint, &bs);
    flush_changed(0, screen()->h);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, stopwatch.running ? 100 : 1000)) {
      if (!stopwatch.running && screen_idle()) return false;
      if (stopwatch.running) last_activity = now_ms();  // contando, a tela fica acesa
      continue;
    }
    if (app_back(&e, g)) return false;
    int action = tapped(g, &bs);
    if (pressed_button(&e, g, BTN_BOOT)) action = stopwatch.running || !board()->plus ? 0 : focus;
    if (pressed_button(&e, g, BTN_PLUS)) {
      if (stopwatch.running) action = 1;
      else focus = (focus + 1) % count;
    }
    if (action < 0) continue;
    now = now_ms();
    note[0] = 0;
    if (action == 0) stopwatch_toggle(now);       // Iniciar, Pausar, Continuar
    else if (stopwatch.running) stopwatch_lap(now);  // Volta
    else if (action == 1) stopwatch_reset(), focus = 0;  // Zerar
    else {                                         // Anotar na conversa
      char text[160];
      int n = snprintf(text, sizeof text, "Cronômetro: %s", elapsed);
      for (int i = 0; i < stopwatch.laps && i < 5 && n < (int)sizeof text; i++) {
        char at[16];
        format_duration(stopwatch.lap_at[stopwatch.laps - 1 - i < STOPWATCH_LAPS ? stopwatch.laps - 1 - i : 0], true,
                        at, sizeof at);
        n += snprintf(text + n, sizeof text - n, "%s%s", i ? ", " : " · voltas: ", at);
      }
      if (stopwatch_note(text, note, sizeof note, &note_warn)) return true;
    }
  }
}

static void timer_app(void) {
  static const uint16_t STEPS[] = {30, 60, 120, 180, 300, 600, 900, 1200, 1500, 1800, 2700, 3600, 5400, 7200};
  const int n_steps = (int)(sizeof STEPS / sizeof *STEPS);
  countdown.set_s = settings.timer_s ? settings.timer_s : 300;
  app_buttons_t bs;
  for (;;) {
    int64_t now = now_ms(), left = countdown_left(now);
    bool stopped = !countdown_running() && !countdown_paused();
    char text[16];
    format_duration((left + 999) / 1000 * 1000, false, text, sizeof text);
    int done = stopped ? 0 : (int)(100 - left * 100 / (countdown.set_s * 1000LL));
    static const char *const STOPPED[] = {"Iniciar"}, *const RUNNING[] = {"Pausar", "Zerar"},
                             *const PAUSED[] = {"Continuar", "Zerar"};
    const char *const *labels = stopped ? STOPPED : countdown_running() ? RUNNING : PAUSED;
    int count = stopped ? 1 : 2;
    const char *hint = !board()->plus ? (stopped ? "Toque em - e + · BOOT inicia" : "BOOT pausa · deslize p/ baixo volta")
                       : stopped      ? "PLUS muda · BOOT inicia · PWR sai"
                                      : "BOOT pausa · PLUS zera · PWR sai";
    ui_draw_timer(fb, text, done, stopped, labels, count, -1, hint, &bs);
    flush_changed(0, screen()->h);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, countdown_running() ? 250 : 1000)) {
      if (countdown_running()) last_activity = now_ms();  // contando, a tela fica acesa (fora dela, toca do mesmo jeito)
      else if (screen_idle()) break;
      continue;
    }
    if (app_back(&e, g)) break;
    int action = tapped(g, &bs), adjust = 0;
    if (g == TOUCH_TAP && stopped) {
      int x, y;
      touch_where(&x, &y);
      adjust = ui_timer_adjust_hit(x, y);
    }
    if (pressed_button(&e, g, BTN_BOOT)) action = 0;
    if (pressed_button(&e, g, BTN_PLUS)) {
      if (stopped) adjust = 1;
      else action = 1;
    }
    if (adjust) {
      int i = 0;
      while (i < n_steps - 1 && STEPS[i] < countdown.set_s) i++;
      i = adjust > 0 ? (i + 1) % n_steps : (i + n_steps - 1) % n_steps;
      countdown.set_s = STEPS[i];
      settings.timer_s = STEPS[i];
      continue;
    }
    if (action == 0) {
      if (stopped) settings_save();  // o tempo escolhido fica para a próxima vez
      countdown_toggle(now_ms());
      LOGI(TAG, "temporizador %s (%d s)", countdown_running() ? "contando" : "pausado", countdown.set_s);
    } else if (action == 1) {
      countdown_stop();
      LOGI(TAG, "temporizador zerado");
    }
  }
}

// Calorias: a pessoa diz o que comeu e a fala vai ao agente escolhido marcada como do app; a resposta (a soma do dia)
// chega na tela principal, como qualquer outra. true: foi falar (o menu fecha).
static bool calories_app(void) {
  const char *hint = board()->pwr ? "PWR volta" : "Deslize p/ baixo volta";
  for (;;) {
    const agent_t *a = agent_count ? &agents[current] : NULL;
    ui_draw_calories(fb, a, a ? a->name : "o agente", talk_blocker() ? talk_blocker() : "", hint);
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 1000)) {
      if (screen_idle()) return false;
      continue;
    }
    if (app_back(&e, g)) return false;
    if (pressed_button(&e, g, BTN_BOOT) || g == TOUCH_HOLD) {
      if (talk_blocker()) continue;  // o motivo já está na tela
      talk_by(g == TOUCH_HOLD, "calorias");
      return true;
    }
  }
}

// ---- Menu de ícones ----
// Uma grade de toque com o que o Charm faz além de conversar. Toque: um ícone abre, deslizar para os lados troca a
// página, para baixo volta. Botões (onde há PLUS): PLUS passa ao próximo ícone, BOOT abre, PWR volta; sem PLUS, BOOT
// passa a página. Cada ícone volta ao menu quando termina.

static void open_settings(void) {
  settings_exit_t open = settings_screen();
  if (open == OPEN_WIFI) wifi_menu();
  if (open == OPEN_PAIRING) pairing_then_connect();
  if (open == OPEN_UPDATE) update_flow(false);
  if (open == OPEN_SELFTEST) selftest();
  if (open == OPEN_SHUTDOWN) power_off("Pelos Ajustes");
}

// Voltar de uma tela de consulta: PWR, BOOT, ou deslizar para baixo ou para a direita.
static bool back_input(const button_event_t *e, touch_gesture_t g) {
  if (g == TOUCH_DOWN || g == TOUCH_RIGHT) return true;
  return g == TOUCH_NONE && e->pressed && (e->button == BTN_PWR || e->button == BTN_BOOT);
}

static const char *back_hint(void) {
  return board()->pwr ? "PWR volta" : "Deslize p/ baixo volta";
}

static void battery_screen(void) {
  for (;;) {
    power_update();
    power_t p = power_get();
    char line[64];
    if (!p.battery) snprintf(line, sizeof line, "Sem bateria · ligado no USB");
    else if (p.charging) snprintf(line, sizeof line, "Carregando · %u,%02u V", p.mv / 1000, p.mv % 1000 / 10);
    else if (p.usb) snprintf(line, sizeof line, "Cheia no USB · %u,%02u V", p.mv / 1000, p.mv % 1000 / 10);
    else snprintf(line, sizeof line, "Na bateria · %u,%02u V%s", p.mv / 1000, p.mv % 1000 / 10,
                  p.percent <= 20 ? " · ligue no USB" : "");
    ui_draw_charging(fb, &p, anim_t(), line);
    ui_draw_hint(fb, back_hint());
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (input_wait(&e, &g, p.charging ? 250 : 1000)) {
      if (back_input(&e, g)) return;
    } else if (screen_idle()) {
      return;
    }
  }
}

static void volume_screen(void) {
  const char *hint = board()->plus ? "PLUS sobe · BOOT desce · PWR volta"
                                   : "Toque em - ou +, ou deslize · para baixo volta";
  for (;;) {
    ui_draw_volume(fb, settings.volume, hint);
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 1000)) {
      if (screen_idle()) break;
      continue;
    }
    int dir = 0;
    bool pressed = g == TOUCH_NONE && e.pressed;
    if (g == TOUCH_DOWN || (pressed && e.button == BTN_PWR)) break;
    if (g == TOUCH_LEFT || (pressed && e.button == BTN_BOOT)) dir = -1;
    if (g == TOUCH_RIGHT || g == TOUCH_UP || (pressed && e.button == BTN_PLUS)) dir = 1;
    if (g == TOUCH_TAP) {
      int x, y;
      touch_where(&x, &y);
      dir = ui_volume_hit(x, y);
    }
    if (!dir) continue;
    settings_step(SET_VOLUME, dir);
    settings_changed(SET_VOLUME);  // aplica e toca o som no volume novo
  }
  settings_save();
}

static void find_info_screen(void) {
  const char *hint = board()->plus ? "BOOT testa o som · PWR volta" : "Toque no botão · deslize p/ baixo volta";
  const char *note = "";
  for (;;) {
    ui_draw_find_info(fb, note, hint);
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 1000)) {
      if (screen_idle()) break;
      continue;
    }
    bool pressed = g == TOUCH_NONE && e.pressed;
    if (g == TOUCH_DOWN || g == TOUCH_RIGHT || (pressed && e.button == BTN_PWR)) break;
    int x = 0, y = 0;
    if (g == TOUCH_TAP) touch_where(&x, &y);
    if ((pressed && e.button == BTN_BOOT) || (g == TOUCH_TAP && ui_find_info_hit(x, y))) {
      audio_stop();
      tones_play(TONES_FIND, 4, 30000);  // o som de verdade, uma volta: é ele que toca quando o app procura
      note = "Assim ele toca quando você procura";
    }
  }
}

static void about_screen(void) {
  char screen_text[32], server[128], memory[32];
  const screen_t *s = screen();
  snprintf(screen_text, sizeof screen_text, "%d×%d%s%s", s->w, s->h, s->round ? " redonda" : "", s->oled ? " AMOLED" : "");
  config_server(server, sizeof server);
  const char *host = strstr(server, "://") ? strstr(server, "://") + 3 : server;
  server_pairing_t p;
  server_pairing(&p);
  const char *account = server_paired() ? (p.org[0] ? p.org : "conectado") : "não conectado";
  wifi_status_t w = wifi_status();
  const char *wifi_text = w.state == WIFI_CONNECTED ? w.ip : "sem rede";
  snprintf(memory, sizeof memory, "%u KB · %u KB", (unsigned)os_free_internal_kb(), (unsigned)os_free_big_kb());
  const char *labels[] = {"Versão", "Placa", "Tela", "Servidor", "Conta", "Endereço", "Fuso", "Livre: RAM · PSRAM"};
  const char *values[] = {CHARM_FIRMWARE, board()->name, screen_text, host, account, wifi_text, tz.zone, memory};
  const int n = (int)(sizeof labels / sizeof *labels);
  int sel = 0;
  for (;;) {
    ui_draw_menu(fb, "Sobre o Charm", labels, values, n, sel,
                 has_touch ? "Deslize rola · direita volta" : "PLUS rola · PWR volta");
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 5000)) {
      if (screen_idle()) break;
      continue;
    }
    bool pressed = g == TOUCH_NONE && e.pressed;
    if (g == TOUCH_RIGHT || (pressed && (e.button == BTN_PWR || e.button == BTN_BOOT))) break;
    if (g == TOUCH_DOWN || (pressed && e.button == BTN_PLUS)) sel = (sel + 1) % n;
    else if (g == TOUCH_UP) sel = sel > 0 ? sel - 1 : 0;
  }
}

// O que cada ícone mostra do aparelho agora.
// ---- Atalhos de anotar e o gravador (ADR 0308 do agentes.chat) ----

// O que dizer num atalho conhecido; um atalho novo do servidor fica com o geral.
static const char *shortcut_example(const char *id) {
  if (!strcmp(id, "gastos")) return "“Almoço, 32 reais no débito”";
  if (!strcmp(id, "lista")) return "“Acabou o café e o leite”";
  if (!strcmp(id, "treino")) return "“Supino, 3 séries de 10 com 40 kg”";
  if (!strcmp(id, "nota")) return "“Ligar para o contador amanhã cedo”";
  return "“O que você quer anotar”";
}

// Um atalho de anotar: segurar e falar manda a fala ao agente dele, que guarda onde deve (a planilha de gastos, a
// lista, o treino, as notas). Sem internet ela fica guardada. true: foi falar (a resposta chega na tela principal).
static bool shortcut_app(int index) {
  link_shortcut_t list[ICON_SHORTCUTS];
  if (index >= capture_shortcuts(list, ICON_SHORTCUTS)) return false;
  const link_shortcut_t *sc = &list[index];
  const char *hint = board()->pwr ? "PWR volta" : "Deslize p/ baixo volta";
  for (;;) {
    char line[160] = "";
    bool blocked = false;
    int waiting = capture_waiting();
    if (talk_blocker()) {
      char why[96];
      if (server_paired() && capture_can_keep(why, sizeof why))
        snprintf(line, sizeof line, "Sem internet: a fala fica guardada e vai quando ela voltar");
      else
        snprintf(line, sizeof line, "%s%s%s", talk_blocker(), server_paired() ? " · " : "", server_paired() ? why : "");
      blocked = !line[0] || strncmp(line, "Sem internet:", 13) != 0;
    } else if (capture_holding()) {
      snprintf(line, sizeof line, "%s", capture_holding());  // não dá para falar? dá: só as guardadas esperam
    } else if (waiting) {
      snprintf(line, sizeof line, waiting == 1 ? "1 fala guardada indo agora" : "%d falas guardadas indo agora",
               waiting);
    }
    ui_draw_shortcut(fb, (icon_t)(ICON_SHORTCUT_1 + index), sc->name, shortcut_example(sc->id), line, blocked, hint);
    present(fb);
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 1000)) {
      if (screen_idle()) return false;
      continue;
    }
    if (app_back(&e, g)) return false;
    if (pressed_button(&e, g, BTN_BOOT) || g == TOUCH_HOLD) {
      if (blocked) continue;  // o motivo já está na tela
      talk_by(g == TOUCH_HOLD, sc->id);
      return true;
    }
  }
}

// O tempo gravado: "4:05" ou "1:04:05".
static void rec_elapsed(int64_t ms, char *out, size_t size) {
  int s = (int)(ms / 1000);
  if (s >= 3600) snprintf(out, size, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
  else snprintf(out, size, "%d:%02d", s / 60, s % 60);
}

// O gravador de conversas: grava até Terminar, em pedaços que vão ao servidor (ou esperam a internet na caixa), e a
// ata chega na DM do agente. Nada do que é dito vira mensagem ou resposta. Enquanto grava, voltar não sai (a gravação
// é desta tela): a linha de baixo diz para terminar antes.
static void rec_app(void) {
  int focus = board()->plus ? 0 : -1;
  char err[160] = "";
  bool screen_was = screen_on;
  for (;;) {
    rec_status_t st;
    rec_status(&st);
    bool going = st.state == REC_LIVE || st.state == REC_PAUSED;
    char elapsed[16], status[200], info1[96] = "", info2[96] = "";
    rec_elapsed(st.ms, elapsed, sizeof elapsed);
    const char *labels[2];
    int nlabels = 0;
    bool warn = false;
    const char *hint = board()->pwr ? "PWR volta" : "Deslize p/ baixo volta";
    switch (st.state) {
      case REC_IDLE:
        snprintf(status, sizeof status, "%s", err[0] ? err : "Grava a conversa e faz a ata na sua DM");
        warn = err[0] != 0;
        snprintf(info1, sizeof info1, "Nada do que for dito vira mensagem");
        snprintf(info2, sizeof info2, "Sem internet, cabem %d min aqui", rec_minutes_left());
        labels[nlabels++] = "Gravar";
        break;
      case REC_LIVE:
      case REC_PAUSED:
        if (st.warn && st.why[0]) snprintf(status, sizeof status, "%s", st.why), warn = true;
        else if (st.state == REC_PAUSED) snprintf(status, sizeof status, "Pausado · nada está sendo gravado");
        else if (link_online()) snprintf(status, sizeof status, "Gravando");
        else snprintf(status, sizeof status, "Sem internet · gravando aqui");
        if (st.waiting) snprintf(info1, sizeof info1, st.waiting == 1 ? "1 pedaço esperando para ir" : "%d pedaços esperando para ir", st.waiting);
        else if (st.segments) snprintf(info1, sizeof info1, st.segments == 1 ? "1 pedaço já no servidor" : "%d pedaços já no servidor", st.segments);
        else snprintf(info1, sizeof info1, "O 1º pedaço vai aos 30 s");
        if (!link_online()) snprintf(info2, sizeof info2, "Ainda cabem %d min sem internet", rec_minutes_left());
        labels[nlabels++] = st.state == REC_PAUSED ? "Continuar" : "Pausar";
        labels[nlabels++] = "Terminar";
        hint = "Termine para sair";
        break;
      case REC_ENDED:
        snprintf(status, sizeof status, "%s", st.why[0] ? st.why : "Gravação terminada");
        warn = st.warn;
        if (st.waiting) {
          snprintf(info1, sizeof info1, st.waiting == 1 ? "Falta enviar 1 pedaço" : "Faltam enviar %d pedaços", st.waiting);
          snprintf(info2, sizeof info2, "Vão com a internet; a ata vem depois");
        } else {
          snprintf(info1, sizeof info1, "A ata chega na sua DM em alguns minutos");
        }
        labels[nlabels++] = "Ok";
        break;
    }
    if (focus >= nlabels) focus = 0;
    const char *info[2] = {info1, info2};
    app_buttons_t bs;
    if (screen_on) {
      ui_draw_recorder(fb, elapsed, status, st.state == REC_LIVE, warn, info, info2[0] ? 2 : info1[0] ? 1 : 0,
                       labels, nlabels, focus, hint, &bs);
      present(fb);
    }
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, going ? 500 : 1000)) {
      if (!screen_idle()) continue;
      if (!going) break;
      if (screen_on) set_screen(false);  // gravando com a tela apagada: a bateria dura mais
      continue;
    }
    if (!screen_on) {  // o toque ou o botão só acende a tela
      set_screen(true);
      continue;
    }
    if (app_back(&e, g)) {
      if (!going) break;
      continue;  // a dica já diz: termine para sair
    }
    int hit = tapped(g, &bs);
    if (hit < 0 && pressed_button(&e, g, BTN_PLUS) && nlabels) focus = (focus + 1) % nlabels;
    if (hit < 0 && pressed_button(&e, g, BTN_BOOT)) hit = focus >= 0 ? focus : 0;
    if (hit < 0 || hit >= nlabels) continue;
    const char *what = labels[hit];
    if (!strcmp(what, "Gravar")) {
      err[0] = 0;
      if (rec_start(agent_count ? agents[current].id : NULL, err, sizeof err)) cue(SND_RECORD);
      else cue(SND_ERROR);
    } else if (!strcmp(what, "Pausar") || !strcmp(what, "Continuar")) {
      rec_pause(!strcmp(what, "Pausar"));
    } else if (!strcmp(what, "Terminar")) {
      rec_stop(NULL);
      cue(SND_SEND);
    } else {
      break;  // Ok
    }
  }
  rec_clear();  // terminada e vista: a próxima vez começa do zero
  if (!screen_on && screen_was) set_screen(true);
}

// A ordem do menu: os atalhos de anotar e o gravador primeiro, depois o resto como sempre.
static void launcher_order(void) {
  icon_t ids[ICON_COUNT];
  int n = 0;
  link_shortcut_t list[ICON_SHORTCUTS];
  int k = capture_shortcuts(list, ICON_SHORTCUTS);
  for (int i = 0; i < k; i++) {
    icon_set_shortcut(i, list[i].icon, list[i].color, list[i].name);
    ids[n++] = (icon_t)(ICON_SHORTCUT_1 + i);
  }
  // Depois dos atalhos, o que se usa na rua (gravar, as telas dos agentes, o foco), os apps e por fim o aparelho.
  if (capture_recorder()) ids[n++] = ICON_REC;
  static const icon_t REST[] = {ICON_MURAL,    ICON_FOCUS,  ICON_REMINDERS, ICON_CLOCK,  ICON_STOPWATCH, ICON_TIMER,
                                ICON_CALORIES, ICON_WIFI,   ICON_BATTERY,   ICON_VOLUME, ICON_UPDATE,    ICON_FIND,
                                ICON_SETTINGS, ICON_ABOUT};
  for (size_t i = 0; i < sizeof REST / sizeof REST[0]; i++) ids[n++] = REST[i];
  launcher_set_order(ids, n);
}

static void launcher_states(icon_state_t *st) {
  for (int i = 0; i < ICON_COUNT; i++) st[i] = (icon_state_t){.level = 100};
  wifi_status_t w = wifi_status();
  int r = wifi_rssi();
  st[ICON_WIFI].level = w.state != WIFI_CONNECTED ? -1 : r >= -55 ? 4 : r >= -65 ? 3 : r >= -75 ? 2 : 1;
  st[ICON_WIFI].alert = w.state != WIFI_CONNECTED;
  power_t p = power_get();
  st[ICON_BATTERY].level = p.battery ? p.percent : 100;
  st[ICON_BATTERY].alert = p.battery && !p.usb && p.percent <= 20;
  st[ICON_VOLUME].level = settings.volume;
  st[ICON_UPDATE].badge = update_pending() != NULL;
  st[ICON_CLOCK].badge = settings.alarm_on;  // o ponto: alarme marcado, contando
  st[ICON_STOPWATCH].badge = stopwatch.running;
  st[ICON_TIMER].badge = countdown_running();
  st[ICON_REMINDERS].badge = reminders_visible() > 0;  // o ponto: há lembrete guardado
  st[ICON_REMINDERS].alert = reminders_missed() >= 0;  // âmbar: um perdido espera a pessoa
  st[ICON_MURAL].badge = mural_count() > 0 || named_timers_running() > 0;  // há tela guardada, ou um timer contando
  st[ICON_FOCUS].badge = focus_active();               // o ponto: em foco
}

// Abre o ícone; true se ele levou a pessoa a falar com o agente (o menu fecha, e a resposta chega na tela principal).
static bool launcher_open(icon_t id) {
  LOGI(TAG, "menu: %s", icon_label(id));
  bool talked = false;
  switch (id) {
    case ICON_CLOCK: clock_app(); break;
    case ICON_STOPWATCH: talked = stopwatch_app(); break;
    case ICON_TIMER: timer_app(); break;
    case ICON_CALORIES: talked = calories_app(); break;
    case ICON_WIFI: wifi_menu(); break;
    case ICON_BATTERY: battery_screen(); break;
    case ICON_VOLUME: volume_screen(); break;
    case ICON_UPDATE: update_flow(false); break;
    case ICON_FIND: find_info_screen(); break;
    case ICON_REMINDERS: reminders_app(); break;
    case ICON_MURAL: talked = mural_app(); break;
    case ICON_SETTINGS: open_settings(); break;
    case ICON_ABOUT: about_screen(); break;
    case ICON_REC: rec_app(); break;
    case ICON_FOCUS: talked = avisos_focus_app(); break;  // um pedido que esperou abre na tela principal
    default:
      if (id >= ICON_SHORTCUT_1 && id < ICON_SHORTCUT_1 + ICON_SHORTCUTS) talked = shortcut_app(id - ICON_SHORTCUT_1);
      break;
  }
  touch_set_hold_ms(700);
  last_activity = now_ms();
  return talked;
}

// Leva a grade do deslocamento `from` ao `to` (pixels) em dois quadros, de onde o dedo soltou até o lugar: o resto
// do caminho já foi feito pelo dedo. Sem transições (tela apagada, bateria fraca), vai direto. Encerra o arrasto.
static void launcher_settle(int page, int from, int to, int focus, const icon_state_t *states) {
  static const int PART[] = {550, 880};  // milésimos do caminho, rápido no começo
  for (int k = 0; k < 2 && motion_allowed(); k++) {
    int y0, y1;
    int64_t t0 = os_us();
    if (!ui_draw_launcher_drag(fb, page, from + (to - from) * PART[k] / 1000, focus, states, &y0, &y1)) break;
    display_flush_rect(fb, 0, y0, screen()->w, y1);
    int spent = (int)((os_us() - t0) / 1000);
    if (spent < 16) os_delay_ms(16 - spent);
  }
  launcher_drag_end();
}

// O menu de ícones. O dedo leva as páginas junto (a vizinha entra do lado), o ícone tocado acende assim que o dedo
// encosta, e as telas entram deslizando: o menu sobe de baixo, um app entra pela direita e volta pela esquerda.
static void launcher(void) {
  launcher_plan_t plan;
  launcher_order();
  launcher_plan(&plan);
  touch_set_hold_ms(700);
  touch_track(true);
  int page = 0, focus = board()->plus ? 0 : -1;
  const char *hint = board()->plus ? "PLUS próximo · BOOT abre · PWR volta" : "Toque abre · deslize p/ baixo volta";
  char waiting_hint[64];
  if (capture_waiting()) {  // o que está guardado aparece no alto, no lugar da dica
    snprintf(waiting_hint, sizeof waiting_hint, capture_waiting() == 1 ? "1 fala esperando a internet"
                                                                       : "%d falas esperando a internet",
             capture_waiting());
    hint = waiting_hint;
  }
  LOGI(TAG, "menu de ícones aberto: %d×%d por página, %d páginas", plan.cols, plan.rows, plan.pages);
  const int step = screen()->frame.w;  // uma página, em pixels
  int band_y0, band_y1;
  launcher_band(&band_y0, &band_y1);
  icon_state_t states[ICON_COUNT];
  int pressed_id = -1;      // o ícone com o dedo em cima (aceso)
  bool dragging = false;    // o dedo leva a página para o lado
  bool no_drag = false;     // neste toque a página não acompanha o dedo (sem memória, sem transições)
  bool full = true;         // a próxima volta desenha a tela inteira
  motion_policy();
  motion_next(MOTION_FROM_BOTTOM);
  for (;;) {
    if (full) {
      launcher_states(states);
      ui_draw_launcher(fb, page, focus, states, hint);
      present(fb);
    }
    full = true;
    button_event_t e;
    touch_gesture_t g;
    if (!input_wait(&e, &g, 2000)) {
      if (screen_idle()) break;
      continue;  // redesenha: o Wi-Fi, a bateria e a versão nova mudam sozinhos
    }
    int dx = 0, dy = 0;
    touch_drag_px(&dx, &dy);
    if (dx > step) dx = step;
    if (dx < -step) dx = -step;
    rect_t cell;
    if (g == TOUCH_PRESS) {  // acende o ícone sob o dedo, só a célula dele
      int x, y;
      touch_where(&x, &y);
      pressed_id = launcher_hit(page, x, y);
      no_drag = false;
      if (pressed_id >= 0 && ui_draw_launcher_press(fb, page, pressed_id, true, states, &cell))
        display_flush_rect(fb, cell.x, cell.y, cell.x + cell.w, cell.y + cell.h);
      full = false;
      continue;
    }
    if (g == TOUCH_MOVE) {
      if (!dragging && !no_drag && plan.pages > 1 && abs(dx) > abs(dy)) dragging = true;
      int y0, y1;
      // O ícone aceso apaga antes: a página do arrasto sai do quadro como ele está.
      if (dragging && pressed_id >= 0) ui_draw_launcher_press(fb, page, pressed_id, false, states, &cell);
      if (dragging && motion_allowed() && ui_draw_launcher_drag(fb, page, dx, focus, states, &y0, &y1)) {
        display_flush_rect(fb, 0, y0, screen()->w, y1);  // a grade vai com o dedo: só as linhas dela vão ao painel
        pressed_id = -1;
      } else if (dragging) {
        dragging = false, no_drag = true;  // sem memória para as páginas, ou sem transições: troca ao soltar
      } else if (pressed_id >= 0) {  // saiu do lugar para cima ou para baixo: o ícone apaga
        if (ui_draw_launcher_press(fb, page, pressed_id, false, states, &cell))
          display_flush_rect(fb, cell.x, cell.y, cell.x + cell.w, cell.y + cell.h);
        pressed_id = -1;
      }
      full = false;
      continue;
    }
    bool dragged = dragging;
    dragging = false;
    pressed_id = -1;
    bool pressed = g == TOUCH_NONE && e.pressed;
    if (g == TOUCH_RELEASE) {  // soltou no meio do caminho: a página volta ao lugar
      if (dragged) launcher_settle(page, dx, 0, focus, states);
      continue;
    }
    if (g == TOUCH_DOWN || (pressed && e.button == BTN_PWR)) break;
    if (g == TOUCH_LEFT || g == TOUCH_RIGHT) {
      if (plan.pages < 2) continue;
      bool next = g == TOUCH_LEFT;
      if (dragged) launcher_settle(page, dx, next ? -step : step, focus, states);
      else motion_next_band(next ? MOTION_FROM_RIGHT : MOTION_FROM_LEFT, band_y0, band_y1);
      page = next ? (page + 1) % plan.pages : (page + plan.pages - 1) % plan.pages;
      continue;
    }
    int open = -1;
    if (g == TOUCH_TAP) {
      int x, y;
      touch_where(&x, &y);
      open = launcher_hit(page, x, y);
    } else if (pressed && e.button == BTN_PLUS) {
      focus = (focus + 1) % launcher_count();
      int to = focus / plan.per_page;
      if (to != page) motion_next_band(MOTION_FROM_RIGHT, band_y0, band_y1);
      page = to;
    } else if (pressed && e.button == BTN_BOOT) {
      if (focus >= 0) open = focus;
      else {  // sem PLUS, o BOOT passa a página
        motion_next_band(MOTION_FROM_RIGHT, band_y0, band_y1);
        page = (page + 1) % plan.pages;
      }
    }
    if (open >= 0) {
      touch_track(false);  // os apps recebem só os gestos de sempre
      motion_next(MOTION_FROM_RIGHT);
      bool talked = launcher_open(launcher_icon(open));
      motion_cancel();  // um app que não desenhou com present() não deixa a transição para outra tela
      touch_track(true);
      if (talked) break;  // foi falar: a resposta chega na tela principal
      motion_next(MOTION_FROM_LEFT);
    }
  }
  launcher_drag_end();
  touch_track(false);
  LOGI(TAG, "menu de ícones fechado");
  touch_set_hold_ms(home_hold_ms());
  last_activity = now_ms();
  motion_next(MOTION_FROM_TOP);
  redraw();  // a principal, ou a resposta que o Mural abriu ao fechar o menu
}

// ---- A ligação ----------------------------------------------------------------------------------------------------
// Falar com o agente em turnos, sem segurar botão: o microfone abre sozinho, o VAD acha o fim de cada fala (call.c)
// e a resposta toca com a legenda na tela. Meio-duplex por padrão: o microfone fecha enquanto o agente fala, e
// interromper é tocar na tela ou apertar o BOOT. Com "Interromper falando" (Ajustes) e o eco cancelado, falar por
// cima também interrompe. Começa pelo botão "Ligar" da tela principal ou por dois toques no BOOT.
#define CALL_ANSWER_MS 10000    // o servidor atende em até isto
#define CALL_REPLY_MS 120000   // uma resposta perdida não deixa o aparelho preso em "Pensando"
#define CALL_DIM_MS 10000       // parada assim, a tela da ligação escurece (a 25% do brilho)
#define CALL_IDLE_MS 45000      // sem ninguém falar, desliga sozinha...
#define CALL_IDLE_WARN_MS 10000 // ...avisando nos últimos 10 s
#define CALL_REOPEN_MS 300      // o microfone reabre depois de o agente terminar
#define CALL_ENDED_MS 2500      // a tela de encerrada
#define CALL_HANGUP_HOLD_MS 1500  // BOOT segurado desliga (o caminho das placas sem PWR)
#define CALL_SAID 2048

BIG_STATIC static struct {
  call_ui_state_t state;
  bool muted, more, echo, drop_replies;
  bool end_pending;  // o agente encerrou durante a fala: acaba quando ela terminar
  char heard[220];
  char said[CALL_SAID];
  int said_len, said_bytes;
  char line[120];
  bool line_warn;
  int64_t line_until;
  int64_t started, ready_at, last_voice, spoke_end;
  char end_text[160];
  bool end_warn;
  agent_t agent;
} call;

static void call_say(const char *text, bool warn, int ms) {
  strlcpy(call.line, text, sizeof call.line);
  call.line_warn = warn;
  call.line_until = now_ms() + ms;
}

// A linha sob o nome: um aviso que ainda vale, ou o estado.
static const char *call_line(bool *warn, char *buf, size_t size) {
  int64_t now = now_ms();
  *warn = false;
  if (now < call.line_until) {
    *warn = call.line_warn;
    return call.line;
  }
  switch (call.state) {
    case CALL_UI_LISTEN: {
      int left = (int)((CALL_IDLE_MS - (now - call.last_voice) + 999) / 1000);
      if (left * 1000 <= CALL_IDLE_WARN_MS) {
        *warn = true;
        snprintf(buf, size, "Desligo em %d s sem conversa", left);
        return buf;
      }
      if (call.muted) {
        *warn = true;
        return has_touch ? "Mudo · toque no mic" : "Mudo · PLUS abre";
      }
      return "Ouvindo";
    }
    case CALL_UI_HEARING: return "Ouvindo você…";
    case CALL_UI_THINKING: return "Pensando…";
    case CALL_UI_SPEAKING:
      if (call.echo && !call.muted) return "Falando · fale para interromper";
      return has_touch ? "Toque para interromper" : "Falando · BOOT interrompe";
    default: return "";
  }
}

static void call_view(ui_call_t *v, char *line_buf, size_t line_size, char *clock, size_t clock_size, char *length,
                      size_t length_size) {
  bool warn;
  const char *line = call_line(&warn, line_buf, line_size);
  time_t t = time(NULL);
  struct tm tm;
  localtime_r(&t, &tm);
  clock[0] = 0;
  if (tm.tm_year + 1900 >= 2025) strftime(clock, clock_size, "%H:%M", &tm);
  int secs = call.ready_at ? (int)((now_ms() - call.ready_at) / 1000) : 0;
  snprintf(length, length_size, "%d:%02d de ligação", secs / 60, secs % 60);
  bool mic = !call.muted && (call.state == CALL_UI_LISTEN || call.state == CALL_UI_HEARING ||
                             (call.echo && (call.state == CALL_UI_SPEAKING || call.state == CALL_UI_THINKING)));
  *v = (ui_call_t){
      .agent = &call.agent,
      .state = call.state,
      .muted = call.muted,
      .mic_open = mic,
      .clock = clock,
      .line = line,
      .line_warn = warn,
      .heard = call.heard,
      .said = call.said,
      .said_bytes = call.said_bytes,
      .hint = call.muted ? "O microfone está fechado: o agente não ouve nada"
                         : has_touch ? "Pode falar, sem segurar nada. Toque no vermelho para desligar."
                                     : "Pode falar, sem segurar nada. PWR desliga.",
      .ended = call.end_text,
      .ended_warn = call.end_warn,
      .length = call.ready_at ? length : "",
      .t = anim_t(),
  };
}

static void call_pose(agent_pose_t *pose) {
  *pose = (agent_pose_t){0};
  agent_idle_pose(anim_t(), (float)current, call.state == CALL_UI_THINKING, pose);
  if (call.state == CALL_UI_HEARING || call.state == CALL_UI_LISTEN) {  // ouvindo: olhos abertos, pulsa com a voz
    pose->eyes = "wide";
    pose->squash = -call_audio_level() * 0.8f;
  } else if (call.state == CALL_UI_SPEAKING) {  // falando: o rosto no ritmo das sílabas
    pose->expression = ((int)(anim_t() * 5)) % 2 ? "happy" : NULL;
    pose->squash = sinf(anim_t() * 9) * 0.4f;
  } else if (call.state == CALL_UI_ENDED) {
    pose->expression = "closed";
  }
}

// O que está desenhado, para mandar ao painel só o que mudou.
static struct {
  call_ui_state_t state;
  bool muted, more, mic;
  char line[120];
  int said_bytes;
  char heard[220];
} drawn;

static void call_draw(bool full) {
  char line[64], clock[8], length[32];
  ui_call_t v;
  call_view(&v, line, sizeof line, clock, sizeof clock, length, sizeof length);
  agent_pose_t pose;
  call_pose(&pose);
  if (call.more) {
    if (full || !drawn.more) {
      ui_draw_call_more(fb, &v, settings.volume, board()->plus ? "PLUS também muda o volume" : "");
      present(fb);
    }
  } else if (full || drawn.more || drawn.state != v.state || drawn.muted != v.muted) {
    ui_draw_call(fb, &v, &pose);
    present(fb);
  } else {
    int y0, y1;
    if (strcmp(drawn.line, v.line) || drawn.mic != v.mic_open) {
      ui_draw_call_header(fb, &v, &y0, &y1);
      flush_changed(y0, y1);
    }
    if (drawn.said_bytes != v.said_bytes || strcmp(drawn.heard, v.heard)) {
      ui_draw_call_text(fb, &v, &y0, &y1);
      flush_changed(y0, y1);
    }
    ui_draw_call_motion(fb, &v, &pose, &y0, &y1);
    flush_changed(y0, y1);
  }
  drawn.state = v.state;
  drawn.muted = v.muted;
  drawn.more = call.more;
  drawn.mic = v.mic_open;
  drawn.said_bytes = v.said_bytes;
  strlcpy(drawn.line, v.line, sizeof drawn.line);
  strlcpy(drawn.heard, v.heard, sizeof drawn.heard);
}

// O microfone de acordo com o estado: aberto esperando a pessoa; com o eco, aberto também enquanto o agente pensa
// ou fala (falar por cima interrompe); fechado no mudo, chamando e enquanto o microfone reabre.
static void call_mic(void) {
  call_mic_t mic = CALL_MIC_OFF;
  if (!call.muted) {
    if (call.state == CALL_UI_LISTEN || call.state == CALL_UI_HEARING) mic = CALL_MIC_TURN;
    else if (call.echo && (call.state == CALL_UI_SPEAKING || call.state == CALL_UI_THINKING)) mic = CALL_MIC_BARGE;
  }
  if (call.state == CALL_UI_SPEAKING && !audio_speaking() && mic == CALL_MIC_BARGE) mic = CALL_MIC_OFF;
  call_audio_mic(mic);
}

// Interromper o agente (toque, BOOT ou a voz por cima): o som para aqui na hora, o servidor para a fala e esvazia o
// que ia dizer, e o microfone abre.
static void call_interrupt(const char *how, bool by_voice) {
  bool speaking = audio_speaking();
  audio_stop();
  if (!by_voice) link_interrupt();
  call.drop_replies = true;  // o que ainda chegar dessa resposta não toca
  call.said_bytes = call.said_len;
  call.state = CALL_UI_LISTEN;
  call.last_voice = now_ms();
  LOGI(TAG, "ligação: agente interrompido (%s, %s)", how, speaking ? "falando" : "pensando");
  call_say("Interrompido · pode falar", false, 2500);
}

static void call_toggle_mute(void) {
  call.muted = !call.muted;
  call.last_voice = now_ms();
  LOGI(TAG, "ligação: microfone %s", call.muted ? "fechado" : "aberto");
}

static void call_volume(int dir) {
  settings_step(SET_VOLUME, dir);
  audio_volume(settings.volume);
  settings_save();
}

// Um evento da conexão durante a ligação. false: a ligação acabou (`call.end_text` diz por quê).
static bool call_link(link_event_t *e) {
  bool ours = strcmp(e->agent, call.agent.id) == 0;
  switch (e->type) {
    case LINK_CALL_READY:
      if (!ours || call.state != CALL_UI_CALLING) return true;
      {
        char why[120];
        if (!call_audio_open(settings.barge, why, sizeof why)) {
          snprintf(call.end_text, sizeof call.end_text, "%s · desligue e tente de novo", why);
          call.end_warn = true;
          return false;
        }
        call.echo = call_audio_echo();
        if (why[0]) call_say(why, true, 6000);  // pediu o eco e não deu: segue sem ele, e diz por quê
      }
      call.ready_at = call.last_voice = now_ms();
      LOGI(TAG, "ligação atendida por %s%s", call.agent.name, call.echo ? ", com o cancelamento de eco" : "");
      cue(SND_RECORD);
      audio_wait_cue();  // o microfone só abre depois dele
      call.state = CALL_UI_LISTEN;
      return true;
    case LINK_CALL_END:
      if (e->agent[0] && !ours) return true;
      strlcpy(call.end_text, e->text[0] ? e->text : e->live ? "O agente encerrou a ligação" : "O servidor encerrou a ligação",
              sizeof call.end_text);
      call.end_warn = !e->live && call.state == CALL_UI_CALLING;
      if (audio_speaking()) {  // a despedida termina de tocar
        call.end_pending = true;
        return true;
      }
      return false;
    case LINK_OFFLINE:
      strlcpy(call.end_text, "A conexão caiu e a ligação acabou · ligue de novo quando voltar", sizeof call.end_text);
      call.end_warn = true;
      handle_link(e);
      return false;
    case LINK_HEARD:
      if (!ours) return true;
      strlcpy(call.heard, e->text, sizeof call.heard);
      if (!e->text[0]) {
        call_say("Não entendi · fale de novo", true, 3000);
        call.state = CALL_UI_LISTEN;
        call.last_voice = now_ms();
      }
      return true;
    case LINK_REPLY:
      if (!ours || e->history) {
        reply_enqueue(e);  // de outro agente: espera o fim da ligação
        return true;
      }
      if (call.drop_replies) {
        LOGI(TAG, "ligação: resposta interrompida descartada (segue na conversa do app)");
        return true;
      }
      if (e->failed) {
        call_say(e->text[0] ? e->text : "O agente não respondeu", true, 5000);
        call.state = CALL_UI_LISTEN;
        call.last_voice = now_ms();
        return true;
      }
      const char *text = e->reply.text ? e->reply.text : "";
      if (strlcpy(call.said, text, sizeof call.said) >= sizeof call.said) {
        size_t end = sizeof call.said - 1;
        while (end && ((unsigned char)text[end] & 0xc0) == 0x80) end--;
        call.said[end] = 0;
      }
      call.said_len = (int)strlen(call.said);
      call.said_bytes = 0;
      if (e->reply.stream) {
        audio_play_stream(e->reply.stream);
        e->reply.stream = NULL;
      } else if (e->reply.pcm && e->reply.frames) {
        audio_play(e->reply.pcm, e->reply.frames);
        e->reply.pcm = NULL;
      } else {  // sem voz ("Falar respostas" desligado): o texto inteiro, e o microfone volta
        call.said_bytes = call.said_len;
        call.state = CALL_UI_LISTEN;
        call.last_voice = now_ms();
        return true;
      }
      call.state = CALL_UI_SPEAKING;
      call.spoke_end = 0;
      return true;
    case LINK_ERROR:
      call_say(e->text[0] ? e->text : "Erro no servidor", true, 4000);
      if (call.state == CALL_UI_THINKING) {
        call.state = CALL_UI_LISTEN;
        call.last_voice = now_ms();
      }
      return true;
    case LINK_FIND:
      strlcpy(call.end_text, "Alguém está procurando este Charm", sizeof call.end_text);
      call.end_warn = true;
      return false;  // a procura toca depois da ligação (o evento é tratado ao sair)
    case LINK_UPDATE:
    case LINK_UNAUTHORIZED:
      strlcpy(call.end_text, e->type == LINK_UPDATE ? "Atualização pedida pelo app" : "Charm removido no agentes.chat",
              sizeof call.end_text);
      call.end_warn = true;
      return false;
    default:
      handle_link(e);  // o estado dos outros agentes, os pedidos e os lembretes ficam guardados
      return true;
  }
}

// Um evento da voz (call.c).
static void call_voice(call_ev_t ev) {
  switch (ev) {
    case CALL_EV_BARGE:
      call_interrupt("falou por cima", true);
      call.state = CALL_UI_HEARING;
      break;
    case CALL_EV_SPEECH:
      call.state = CALL_UI_HEARING;
      call.last_voice = now_ms();
      break;
    case CALL_EV_SENT:
    case CALL_EV_LONG:
      call.state = CALL_UI_THINKING;
      call.last_voice = now_ms();
      call.drop_replies = false;
      call.heard[0] = 0;
      call.said[0] = 0, call.said_len = call.said_bytes = 0;
      if (ev == CALL_EV_LONG) call_say("Fala longa: enviei até aqui", false, 3000);
      break;
    case CALL_EV_NOISE:
      if (call.state == CALL_UI_HEARING) call.state = CALL_UI_LISTEN;
      break;
    case CALL_EV_FAILED:
      call_say("A fala não foi · confira o Wi-Fi", true, 4000);
      call.state = CALL_UI_LISTEN;
      call.last_voice = now_ms();
      break;
  }
}

static void call_screen(void) {
  const char *blocked = talk_blocker();
  if (!blocked && !link_server_has("call")) blocked = "Este agentes.chat ainda não atende ligações · atualize o servidor";
  if (!blocked && !agent_count) blocked = "Nenhum agente para ligar";
  if (!blocked && agents[current].no_ai[0]) blocked = agents[current].no_ai;
  if (blocked) {
    show_note(blocked, true, 3000);
    return;
  }
  memset(&call, 0, sizeof call);
  memset(&drawn, 0, sizeof drawn);
  call.agent = agents[current];
  call.state = CALL_UI_CALLING;
  call.started = now_ms();
  call_on = true;
  audio_stop();
  talking_now = true;
  apply_radio_sleep();
  set_screen(true);
  LOGI(TAG, "ligando para %s", call.agent.name);
  bool live = link_call_start();
  if (!live) {
    strlcpy(call.end_text, "Sem conexão com o agentes.chat", sizeof call.end_text);
    call.end_warn = true;
  }
  call_draw(true);
  const char *hangup_why = "hangup";
  int64_t boot_down = -1, pwr_down = -1, plus_down = -1, frame = 0;
  // A energia na ligação: o processador a 240 MHz só desenhando, com a fala da pessoa subindo (o Opus) e com o eco
  // ligado; a tela escurece parada; o amplificador e o microfone descansam na fase que não os usa.
  bool held_fast = false;
  call_ui_state_t seen_state = call.state;
  int seen_said = -1;
  char seen_heard[sizeof call.heard] = "";
  int64_t seen_at = now_ms();
  bool dim = false;
  link_event_t deferred = {0};  // o evento que encerrou a ligação e é de outra tela (a procura)
  bool has_deferred = false;
  while (live) {
    int64_t now = now_ms();
    last_activity = now;  // a tela fica acesa na ligação
    // O fim da fala precede a transcrição, mesmo quando os dois já chegaram neste quadro.
    call_ev_t ev;
    while (call_audio_event(&ev)) call_voice(ev);
    link_event_t le;
    while (live && link_wait(&le, 0)) {
      live = call_link(&le);
      if (!live && le.type == LINK_FIND) {
        deferred = le, has_deferred = true;
        hangup_why = "find";
      } else link_event_free(&le);
    }
    if (!live) break;
    if (call.end_pending && !audio_speaking()) break;
    if (call.state == CALL_UI_THINKING && now - call.last_voice >= CALL_REPLY_MS) {
      strlcpy(call.end_text, "Sem resposta por 2 min · confira a conversa no app", sizeof call.end_text);
      call.end_warn = true;
      hangup_why = "timeout";
      break;
    }
    // Os tempos: o servidor não atendeu; o agente terminou de falar (o microfone reabre); ninguém fala.
    if (call.state == CALL_UI_CALLING && now - call.started > CALL_ANSWER_MS) {
      strlcpy(call.end_text, "O agentes.chat não atendeu · tente de novo", sizeof call.end_text);
      call.end_warn = true;
      hangup_why = "timeout";
      break;
    }
    if (call.state == CALL_UI_SPEAKING) {
      if (audio_speaking()) {
        call.said_bytes = (int)(audio_play_progress() * call.said_len);
        // O progresso conta bytes, mas a legenda só pode avançar por caracteres inteiros.
        if (call.said_bytes > call.said_len) call.said_bytes = call.said_len;
        while (call.said_bytes > 0 && ((unsigned char)call.said[call.said_bytes] & 0xc0) == 0x80)
          call.said_bytes--;
        // Palavra por palavra: a legenda só muda (e só se redesenha) quando uma palavra inteira foi dita.
        while (call.said_bytes > 0 && call.said_bytes < call.said_len && call.said[call.said_bytes] != ' ')
          call.said_bytes--;
      } else if (!call.spoke_end) {
        call.spoke_end = now;
        call.said_bytes = call.said_len;
      } else if (now - call.spoke_end >= CALL_REOPEN_MS) {
        call.state = CALL_UI_LISTEN;
        call.last_voice = now;
      }
    }
    if (call.state == CALL_UI_LISTEN && now - call.last_voice > CALL_IDLE_MS) {
      strlcpy(call.end_text, "Desliguei: ninguém falou por 45 s", sizeof call.end_text);
      hangup_why = "idle";
      break;
    }
    if (clocks_tick()) {
      hangup_why = "alarm";
      strlcpy(call.end_text, "Desliguei para tocar o aviso", sizeof call.end_text);
      break;
    }
    call_mic();
    // Os botões: PWR desliga; PLUS fecha e abre o microfone; BOOT interrompe, termina a fala, ou desliga segurado.
    button_event_t b;
    bool hang = false;
    while (buttons_wait(&b, 0)) {
      seen_at = now;  // um botão reacende a tela
      if (b.button == BTN_PWR) {
        if (b.pressed) pwr_down = now;
        else if (pwr_down >= 0) hang = true;
      } else if (b.button == BTN_PLUS) {
        if (b.pressed) plus_down = now;
        else if (plus_down >= 0) {
          plus_down = -1;
          if (call.more) call_volume(1);
          else call_toggle_mute();
        }
      } else if (b.button == BTN_BOOT) {
        if (b.pressed) boot_down = now;
        else if (boot_down >= 0) {
          boot_down = -1;
          if (call.state == CALL_UI_SPEAKING || call.state == CALL_UI_THINKING) call_interrupt("BOOT", false);
          else if (call.state == CALL_UI_HEARING) call_audio_send_now();
          else if (call.muted) call_toggle_mute();
        }
      }
    }
    if (boot_down >= 0 && now - boot_down >= CALL_HANGUP_HOLD_MS) hang = true;
    // O toque: os três botões, o "…", e tocar no resto da tela interrompe o agente.
    if (has_touch && !hang) {
      touch_gesture_t g = touch_poll();
      int tx, ty;
      touch_where(&tx, &ty);
      if (g != TOUCH_NONE) seen_at = now;  // um toque reacende a tela
      if (call.more && g == TOUCH_TAP) {
        switch (ui_call_more_hit(tx, ty)) {
          case MORE_HIT_DOWN: call_volume(-1); call_draw(true); break;
          case MORE_HIT_UP: call_volume(1); call_draw(true); break;
          case MORE_HIT_PTT:
            strlcpy(call.end_text, "Segure BOOT ou o dedo no agente para falar", sizeof call.end_text);
            hangup_why = "ptt";
            hang = true;
            break;
          case MORE_HIT_BACK: call.more = false; break;
          default: break;
        }
      } else if (call.more && (g == TOUCH_DOWN || g == TOUCH_RIGHT)) {
        call.more = false;
      } else if (g == TOUCH_TAP) {
        switch (ui_call_hit(tx, ty)) {
          case CALL_HIT_HANGUP: hang = true; break;
          case CALL_HIT_MUTE: if (call.state != CALL_UI_CALLING) call_toggle_mute(); break;
          case CALL_HIT_MORE: if (call.state != CALL_UI_CALLING) call.more = true; break;
          default:
            if (call.state == CALL_UI_SPEAKING || call.state == CALL_UI_THINKING) call_interrupt("toque", false);
            else if (call.state == CALL_UI_HEARING) call_audio_send_now();
        }
      }
    }
    if (hang) {
      if (!call.end_text[0]) strlcpy(call.end_text, "Você desligou", sizeof call.end_text);
      break;
    }
    // O processador: preso a 240 MHz só com o Opus da fala subindo ou o eco ligado; no resto, sobe só para desenhar.
    bool want_fast = call.echo || call_audio_speaking();
    if (want_fast != held_fast) fast(held_fast = want_fast);
    // O que fica parado descansa: o amplificador enquanto se ouve (volta sozinho ao tocar); o microfone (onde é um
    // chip à parte) enquanto o agente fala sem ninguém ouvir por cima.
    if (!audio_playing() && (call.state == CALL_UI_LISTEN || call.state == CALL_UI_HEARING)) audio_amp_rest();
    if (call.state == CALL_UI_SPEAKING && !call.echo) audio_mic_rest();
    audio_idle_tick();  // pensando há mais de 3 s sem som: os codecs desligam
    apply_radio_sleep();
    power_tick();
    stats_tick();
    // A tela escurece depois de 10 s sem mudança e reacende com a legenda, a fala ouvida, outro estado ou um toque.
    if (call.state != seen_state || call.said_bytes != seen_said || strcmp(call.heard, seen_heard) || call.more) {
      seen_state = call.state, seen_said = call.said_bytes, seen_at = now;
      strlcpy(seen_heard, call.heard, sizeof seen_heard);
    }
    bool want_dim = now - seen_at > CALL_DIM_MS;
    if (want_dim != dim) {
      dim = want_dim;
      display_backlight(dim ? (settings.brightness / 4 > 5 ? settings.brightness / 4 : 5) : settings.brightness);
    }
    int frame_ms = battery_low() ? 166 : 83;  // 12 quadros por segundo; 6 com a bateria fraca, como no resto
    if (now - frame >= frame_ms) {
      frame = now;
      fast(true);
      call_draw(false);
      fast(false);
    }
    os_delay_ms(10);
  }
  if (held_fast) fast(false);
  if (dim) display_backlight(settings.brightness);
  // Fim: o servidor sabe (se foi daqui), a voz fecha e a tela diz por quê.
  audio_stop();
  call_audio_close();
  link_call_end(hangup_why);
  int secs = call.ready_at ? (int)((now_ms() - call.ready_at) / 1000) : 0;
  LOGI(TAG, "ligação encerrada (%s) depois de %d s: %s", hangup_why, secs, call.end_text);
  call.state = CALL_UI_ENDED;
  call.more = false;
  call_draw(true);
  int64_t until = now_ms() + CALL_ENDED_MS;
  while (now_ms() < until) {  // um toque ou botão sai antes
    button_event_t b;
    if (buttons_wait(&b, 30) && b.pressed) break;
    if (has_touch && touch_poll() == TOUCH_TAP) break;
  }
  call_on = false;
  talking_now = false;
  apply_radio_sleep();
  last_activity = now_ms();
  if (has_deferred) {
    handle_link(&deferred);
    link_event_free(&deferred);
  }
  if (!strcmp(hangup_why, "ptt")) show_note(call.end_text, false, 3000);
  else if (reply_queued) open_next_reply();
  else show_home();
}

// Um gesto do acelerômetro na tela principal. Com a tela apagada, pegar ou chacoalhar acende (o sensor só mede assim
// com "Acender ao pegar"). Acesa: chacoalhar deixa o agente tonto por um instante, e qualquer movimento conta como uso
// (a tela não apaga na mão de alguém).
static void home_gesture(gesture_t g) {
  // Virar para baixo na tela principal acesa entra em foco; desvirar mostra a saída (avisos.c).
  if ((g == GESTURE_FACE_DOWN || g == GESTURE_FACE_UP) && screen_on && !reply_open && dec_open < 0 && !finding &&
      !call_on && mood == MOOD_IDLE) {
    if (avisos_turned(g == GESTURE_FACE_DOWN)) redraw();
    return;
  }
  if (g != GESTURE_SHAKE && g != GESTURE_PICKUP) return;  // virar para baixo só vale tocando (o alarme, o lembrete)
  last_activity = now_ms();
  if (!screen_on) {
    LOGI(TAG, "%s: acendendo a tela", gesture_name(g));
    set_screen(true);
    return;
  }
  display_backlight(settings.brightness);  // se estava escurecendo para apagar, volta
  if (g == GESTURE_SHAKE && !reply_open && dec_open < 0 && !finding && mood != MOOD_LISTEN) dizzy_until = now_ms() + DIZZY_MS;
}

void app_run(void) {
  power_latch(true);
  // Cada mensagem do servidor vira dezenas de nós pequenos de JSON: na PSRAM eles não fragmentam a RAM interna.
  cJSON_InitHooks(&(cJSON_Hooks){.malloc_fn = os_big_alloc, .free_fn = os_big_free});
  anim_start = now_ms();
  LOGI(TAG, "agentes-charm " CHARM_FIRMWARE " na placa %s (%s); PSRAM livre: %u KB", board()->name, board()->title,
       (unsigned)os_free_big_kb());

  settings_load();
  screen_init();
  display_init();
  buttons_init();
  audio_init();
  audio_volume(settings.volume);
  gestures_start();  // depois do áudio: o sensor divide o I2C com os codecs
  gestures_policy();
  power_init();
  tz_boot();  // o último fuso que o servidor mandou, ou o de Brasília
  reminders_init();
  capture_init();  // a caixa de saída e os atalhos guardados
  mural_init();
  avisos_init();  // o foco, os lugares e o que o `prefs` diz ao servidor
  has_touch = touch_init();
  pm_init();
  link_set_speak(settings.speak);
  update_watch(link_online);
  touch_set_hold_ms(home_hold_ms());
  wifi_init();

  fb = os_big_alloc((size_t)screen()->w * screen()->h * sizeof(uint16_t));
  rec = os_big_alloc(AUDIO_RATE * MAX_SECONDS * sizeof(int16_t));
  assert(fb && rec);

  // Sem bipe ao ligar: a tela diz o que acontece.
  show_home();
  set_screen(true);

  // Um firmware novo (OTA) só fica depois de falar com o servidor (LINK_ONLINE); veja trial_tick. Se ele travar antes
  // disso, o bootloader volta sozinho ao anterior no próximo boot.
  if (ota_pending_verify()) {
    on_trial = true;
    LOGI(TAG, "firmware novo em teste: fica se conectar ao servidor em %d min", TRIAL_MS / 60000);
  }
  // Voltou de um firmware que não deu certo: a tela diz qual e por quê.
  char bad[24];
  if (ota_failed_version(bad, sizeof bad)) {
    char line[96];
    snprintf(line, sizeof line, "A %s não deu certo · voltei para a %s", bad, CHARM_FIRMWARE);
    LOGW(TAG, "%s", line);
    show_note(line, true, 6000);
  }

  if (wifi_status().state == WIFI_NO_NETWORKS) wifi_setup_mode();  // primeira vez

  last_activity = now_ms();
  wifi_state_t shown_wifi = wifi_status().state;
  int64_t plus_down = -1;  // quando PLUS foi apertado; -1 = solto ou já usado
  int64_t pwr_down = -1;   // o mesmo para PWR: toque curto apaga a tela (ou fecha a resposta), segurado desliga
  int pwr_shown = -1;
  int64_t last_minute = 0;
  for (;;) {
    link_event_t le;
    while (link_wait(&le, 0)) {
      if (le.type == LINK_REPLY || le.type == LINK_SENT) last_activity = now_ms();
      handle_link(&le);
      link_event_free(&le);
    }
    if (mood == MOOD_NOTE && now_ms() > note_until) set_mood(MOOD_IDLE);
    motion_policy();
    power_tick();
    find_tick();
    if (!talking_now && !call_on) {  // o que ficou guardado vai, e a tela diz o que aconteceu com ele
      capture_tick();
      char said[160];
      bool said_warn;
      if (capture_note(said, sizeof said, &said_warn) && !reply_open) show_note(said, said_warn, 3500);
    }
    reply_follow_tick();
    stats_tick();
    decisions_expire();
    trial_tick();
    update_tick();
    // Animação, só com a tela acesa: 20 quadros por segundo quando algo acontece, 12 parado, 6 com a bateria fraca.
    // Na tela principal só a área do agente é redesenhada, e só o retângulo que mudou vai ao painel; a tela inteira a
    // cada 10 s (relógio, bateria) ou 1 s carregando. Na resposta, só o rosto pequeno (falando).
    static int64_t last_frame, last_full;
    bool lively = mood == MOOD_LISTEN || mood == MOOD_SENDING || audio_playing() || now_ms() < dizzy_until ||
                  (agent_count && (states[current].busy || states[current].work_live));
    int frame_ms = battery_low() ? 166 : lively ? 50 : 83;
    audio_idle_tick();
    apply_radio_sleep();
    set_doze(!screen_on && !power_get().usb && !audio_playing() && !talking_now && mood != MOOD_SENDING);
    if (screen_on && pwr_shown < 0 && now_ms() - last_frame >= frame_ms) {
      last_frame = now_ms();
      fast(true);
      int64_t frame_t0 = os_us();
      if (finding) {
        show_find();
      } else if (now_ms() < charging_until) {
        power_t p = power_get();
        ui_draw_charging(fb, &p, anim_t(), charging_line);
        present(fb);
      } else if (dec_open >= 0 && !reply_open) {
        // o pedido é uma tela parada; só a espera do servidor tem prazo
        if (dec_sent_at && now_ms() - dec_sent_at > 10000) {
          strlcpy(dec_status, "Sem resposta do servidor · tente de novo", sizeof dec_status);
          dec_warn = true;
          dec_sent_at = 0;
          show_decision();
        }
      } else if (!reply_open) {
        // A tela inteira é desenhada de novo a cada 10 s (1 s carregando), a cada minuto que vira (a hora) e com um aviso
        // na tela; ao painel vai só o que mudou.
        bool charging = power_get().charging;
        static int64_t shown_minute;
        int64_t minute = (int64_t)time(NULL) / 60;
        if (mood == MOOD_NOTE || minute != shown_minute || now_ms() - last_full >= (charging ? 1000 : 10000)) {
          last_full = now_ms();
          shown_minute = minute;
          refresh_home();
        } else {
          agent_pose_t pose;
          home_pose(&pose);
          int y0, y1;
          bool done = agent_count && states[current].done;
          ui_draw_home_agent(fb, agent_count ? &agents[current] : &PLACEHOLDER, done, &pose, &y0, &y1);
          flush_changed(y0, y1);
        }
      } else if (reply_is_sticker()) {
        int y1;
        ui_draw_sticker_frame(fb, &reply_agent, reply_now.sticker, anim_t(), &y1);
        flush_changed(0, y1);
      } else {
        agent_pose_t pose;
        reply_face_pose(&pose);
        ui_draw_reply_face(fb, &reply_agent, &pose);
        present(fb);
      }
      stat_frames++;
      stat_frame_us += os_us() - frame_t0;
      fast(false);
    }
    // A conexão presa (sem resposta do servidor) é refeita do zero, sem esperar ninguém.
    static int64_t last_redraw_wait;
    int64_t waiting = link_waiting_ms();
    if (waiting > 45000 && wifi_status().state == WIFI_CONNECTED && server_paired()) {
      LOGW(TAG, "sem servidor há %lld s: refazendo a conexão", (long long)(waiting / 1000));
      link_stop();
      link_start();
    }
    if (waiting > 8000 && now_ms() - last_redraw_wait > 5000 && !reply_open && screen_on) {
      last_redraw_wait = now_ms();  // a legenda passa de "Conectando…" ao motivo
      show_home();
    }

    gesture_t gest;
    while (gestures_poll(&gest)) home_gesture(gest);

    button_event_t e;
    // Com a tela apagada não há toque nem animação: espera mais (o botão chega na hora pela fila).
    bool got = buttons_wait(&e, !screen_on ? 400 : has_touch ? 30 : 50);
    int64_t t = now_ms();
    if (!reply_open && t - last_minute > 60000) {  // o "update em ~N min" anda sozinho
      last_minute = t;
      if (screen_on && agent_count && states[current].work_live) show_home();
    }

    if (!got && clocks_tick()) {  // o alarme ou o temporizador tocou: volta ao que estava na tela
      redraw();
      continue;
    }
    if (plus_down >= 0 && !finding && t - plus_down >= LONG_PRESS_MS) {
      plus_down = -1;
      if (reply_open) close_reply();
      launcher();  // PLUS segurado: o menu de ícones (os Ajustes estão nele)
      continue;
    }
    if (pwr_down >= 0 && !finding && t - pwr_down >= 800) {  // segurando PWR: a tela conta até desligar
      int left = (int)((PWR_HOLD_MS - (t - pwr_down) + 999) / 1000);
      if (left <= 0) power_off("PWR segurado");
      if (left != pwr_shown) {
        pwr_shown = left;
        char line[64];
        snprintf(line, sizeof line, "Desligando em %d… solte para cancelar", left);
        ui_draw_message(fb, "Desligar?", line);
        present(fb);
      }
    }
    wifi_state_t ws = wifi_status().state;
    if (ws != shown_wifi) {  // o indicador acompanha o estado do Wi-Fi
      if (ws == WIFI_CONNECTED) {
        apply_radio_sleep();
        sys_clock_sync();  // relógio certo: para contar até o próximo update de um trabalho
        if (server_paired()) link_start();
      }
      static bool asked_pairing;  // sem pareamento: oferece uma vez por boot, ao conectar
      if (ws == WIFI_CONNECTED && !asked_pairing && !server_paired()) {
        asked_pairing = true;
        pairing_then_connect();
      }
      shown_wifi = ws;
      redraw();
    }
    // O servidor chegou pelo cabo: sai da conta atual e mostra um código dele.
    if (ws == WIFI_CONNECTED && __atomic_load_n(&connect_pending, __ATOMIC_ACQUIRE)) {
      if (reply_open) close_reply();
      link_stop();
      pairing_then_connect();
      redraw();
      continue;
    }

    touch_gesture_t g = TOUCH_NONE;
    // Placas só de toque: um toque na tela apagada a acende (na Waveshare isso é dos botões).
    if (!board()->pwr && has_touch && !screen_on && touch_down_now()) {
      set_screen(true);
      last_activity = t;
      while (touch_down_now()) os_delay_ms(30);  // o mesmo dedo não vira um toque na tela
      continue;
    }
    if (has_touch && screen_on) {
      g = touch_poll();
      if (g != TOUCH_NONE) last_activity = t;
      if (finding && g != TOUCH_NONE) {  // um toque: a pessoa achou o Charm
        find_stop(FIND_TOUCH);
        continue;
      }
      int tx, ty;
      touch_where(&tx, &ty);
      if (!reply_open && dec_open >= 0 && g != TOUCH_NONE) {
        // O toque vale onde caiu: o texto paginado avança, os botões respondem (recusa à esquerda, aceita à direita, ou
        // a opção tocada). Segurar fora dos botões fala (se "Segurar tela fala"). Só um gesto termina a volta: sem
        // toque, os botões (BOOT, PLUS, PWR) seguem sendo lidos abaixo.
        if (is_quick(&decisions[dec_open])) {
          quick_touched(g, tx, ty);
          continue;
        }
        ui_decision_t v;
        const decision_t *d = &decisions[dec_open];
        int agent_at = link_agent_index(d->agent), option = 0;
        decision_view(d, agent_at >= 0 ? &agents[agent_at] : &PLACEHOLDER, &v);
        ui_decision_hit_t hit = ui_decision_hit(&v, tx, ty, &option);
        if (g == TOUCH_TAP || g == TOUCH_DOUBLE) decision_touched(hit, option);
        else if (g == TOUCH_HOLD && (hit == DEC_HIT_NONE || hit == DEC_HIT_TEXT) && settings.touch_talk) decision_talk(true);
        else if (g == TOUCH_DOWN) close_decision();
        continue;
      }
      // O botão "Ligar": um toque, ou dois rápidos (quem não viu resposta no primeiro toca de novo).
      if (!reply_open && (g == TOUCH_TAP || g == TOUCH_DOUBLE) && ui_home_call_at(tx, ty)) {
        call_screen();
        continue;
      }
      if (!reply_open && g == TOUCH_TAP && ty >= 44 && reminders_missed() >= 0) {  // a legenda chama: "toque para ver"
        motion_next(MOTION_FROM_BOTTOM);
        reminder_screen(reminders_at(reminders_missed())->id, false);
        redraw();
        continue;
      }
      if (!reply_open && g == TOUCH_TAP && ui_home_settings_at(tx, ty)) {  // o botão "Ajustes"
        open_settings();
        redraw();
        continue;
      }
      if (!reply_open && g == TOUCH_TAP && ui_home_reminders_at(tx, ty)) {  // o cartão do próximo lembrete
        motion_next(MOTION_FROM_BOTTOM);
        reminders_app();
        redraw();
        continue;
      }
      if (!reply_open && g == TOUCH_TAP && ty >= 44 && agent_count && decision_of_agent(current) >= 0) {
        open_decision(decision_of_agent(current));
        continue;
      }
      if (!reply_open && g == TOUCH_HOLD && ui_home_clock_at(tx, ty)) {
        // O relógio: segurar até CLOCK_HOLD_MS abre os Ajustes (soltar antes não faz nada).
        int64_t from = t - home_hold_ms();
        while (touch_down_now() && now_ms() - from < CLOCK_HOLD_MS) os_delay_ms(30);
        if (now_ms() - from >= CLOCK_HOLD_MS) {
          open_settings();
          last_activity = now_ms();
        }
        continue;
      }
      if (!reply_open && g == TOUCH_HOLD && settings.touch_talk && agent_count) {
        talk_by(true, NULL);  // segurar o dedo no agente: fala enquanto segura
        last_activity = now_ms();
        continue;
      }
      if (!reply_open && g == TOUCH_TAP && ty >= 44 && agent_count) {
        if (!link_online()) show_note("Sem conexão com o agentes.chat", true, 2000);
        else {
          link_last(current);  // a última conversa com ele chega como LINK_LAST
          show_note("Buscando a última conversa…", false, 4000);
        }
        continue;
      }
      if (reply_open) {
        if (g != TOUCH_NONE) reply_input(NULL, g);
      } else if (g == TOUCH_LEFT) choose(current + 1, MOTION_FROM_RIGHT);
      else if (g == TOUCH_RIGHT) choose(current - 1, MOTION_FROM_LEFT);
      else if (g == TOUCH_UP) launcher();  // deslizar para cima: o menu de ícones
    }

    if (!got) {
      int64_t idle = t - last_activity;
      bool busy = mood == MOOD_SENDING || anyone_busy() || reply_open || dec_open >= 0 || finding;
      // A resposta fica aberta até PWR; a tela só apaga depois da fala, como em qualquer outra tela.
      if (screen_on && !finding && !audio_playing() && settings.screen_s && idle > settings.screen_s * 1000LL) set_screen(false);
      // Escurece nos últimos 8 s antes de apagar (qualquer toque ou botão volta ao brilho).
      static bool dimmed;
      bool dim = screen_on && !finding && !audio_playing() && settings.screen_s >= 15 && idle > settings.screen_s * 1000LL - 8000;
      if (dim != dimmed) {
        dimmed = dim;
        if (screen_on) display_backlight(dim ? (settings.brightness / 4 > 5 ? settings.brightness / 4 : 5) : finding ? 100 : settings.brightness);
      }
      if (!busy && !power_get().usb && settings.power_s && idle > settings.power_s * 1000LL) {
        power_off("Sem uso pelo tempo dos Ajustes");
      }
      continue;
    }

    last_activity = t;
    LOGI(TAG, "botão %s %s", button_name(e.button), e.pressed ? "apertado" : "solto");
    if (finding) {  // qualquer botão para o som; o aperto não vira mais nada
      plus_down = pwr_down = -1;
      pwr_shown = -1;
      if (e.pressed) find_stop(FIND_BUTTON);
      continue;
    }
    if (!screen_on) {  // com a tela apagada, o primeiro aperto só acende
      if (e.pressed) set_screen(true);
      plus_down = -1;
      continue;
    }
    if (!reply_open && dec_open >= 0 && e.pressed && (e.button == BTN_BOOT || e.button == BTN_PLUS)) {
      if (e.button == BTN_PLUS) {
        decision_plus();
        continue;
      }
      // BOOT: um toque confirma; segurado, fala a resposta com a voz.
      bool released = false;
      int64_t from = now_ms();
      button_event_t up;
      while (!released && now_ms() - from < TALK_HOLD_MS)
        if (buttons_wait(&up, 30) && up.button == BTN_BOOT && !up.pressed) released = true;
      if (released) decision_boot();
      else decision_talk(false);
      last_activity = now_ms();
      continue;
    }
    if (e.button == BTN_PLUS) {
      if (e.pressed) {
        plus_down = t;
      } else if (plus_down >= 0) {  // toque curto: o próximo agente, ou a próxima página da resposta
        plus_down = -1;
        if (reply_open) {
          button_event_t press = {.button = BTN_PLUS, .pressed = true};
          reply_input(&press, TOUCH_NONE);
        } else {
          choose(current + 1, MOTION_FROM_RIGHT);
        }
      }
      continue;
    }
    if (e.button == BTN_PWR) {
      if (e.pressed) {
        pwr_down = t;
        pwr_shown = -1;
      } else if (pwr_down >= 0) {
        bool held = pwr_shown >= 0;  // a contagem apareceu: só cancela
        pwr_down = -1;
        pwr_shown = -1;
        if (held) redraw();
        else if (reply_open) close_reply();
        else if (dec_open >= 0 && is_quick(&decisions[dec_open])) quick_back();  // uma pergunta para trás
        else if (dec_open >= 0) close_decision();  // fica esperando: tocar no agente abre de novo
        else set_screen(false);
      }
      continue;
    }
    if (!e.pressed) continue;
    if (reply_open) {
      reply_input(&e, TOUCH_NONE);
      continue;
    }
    if (e.button == BTN_BOOT) {
      talk();
      last_activity = now_ms();
    }
  }
}
