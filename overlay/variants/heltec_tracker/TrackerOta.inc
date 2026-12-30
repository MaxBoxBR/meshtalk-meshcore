// Included by LocalMonitor.cpp. Only the serial/admin CLI can grant a one-shot
// permit for a specific SHA-256. No reusable secret ever goes through HTTP.
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include <esp_system.h>

static const char otaPanel[] PROGMEM = R"HTML(
<section class="card" style="margin-top:20px">
<h2>Atualizar firmware</h2>
<p>Heltec Wireless Tracker V1 · Repetidor MeshTalk · <span id="build"></span></p>
<p>Use somente o arquivo <b>.update.bin</b> deste modelo. Mantenha a alimentação ligada.</p>
<p>Autorize o SHA-256 do arquivo pelo console de administrador ou USB:
<code>ota allow SHA256</code>. O código retornado vale por 5 minutos e um envio.</p>
<form id="otaForm"><input id="image" type="file" accept=".bin" required>
<p><label>Código de uso único <input id="token" autocomplete="off" maxlength="16" pattern="[0-9a-fA-F]{16}" required></label></p>
<button id="upload">Enviar e reiniciar</button> <progress id="progress" value="0" max="100"></progress>
</form><p id="result" role="status"></p></section>
<script>
const el=id=>document.getElementById(id);
async function otaInfo(){
 const r=await fetch('/api/ota',{cache:'no-store'});if(!r.ok)throw Error();
 const d=await r.json();el('build').textContent=d.build+' · '+d.slot;
 return d;
}
otaInfo().then(d=>{if(!d.capacity)el('result').textContent='Sem partição disponível para atualização.'}).catch(()=>el('result').textContent='Não foi possível consultar a versão.');
el('otaForm').onsubmit=async e=>{
 e.preventDefault();const file=el('image').files[0], result=el('result');
 if(!file||!file.name.toLowerCase().endsWith('.update.bin')){result.textContent='Selecione o arquivo .update.bin.';return}
 const d=await otaInfo().catch(()=>null);
 if(!d||!d.ready||!file.size||file.size>d.capacity){result.textContent='Verifique a autorização, a conexão e o tamanho do arquivo.';return}
 if(!confirm('Instalar '+file.name+' e reiniciar o repetidor?'))return;
 const xhr=new XMLHttpRequest();xhr.open('POST','/api/ota');xhr.timeout=180000;
 xhr.setRequestHeader('Content-Type','application/octet-stream');
 xhr.setRequestHeader('X-MeshTalk-OTA',el('token').value.toUpperCase());
 el('token').value='';el('upload').disabled=true;el('progress').value=0;
 result.textContent='Enviando…';
 xhr.upload.onprogress=e=>{if(e.lengthComputable)el('progress').value=100*e.loaded/e.total};
 xhr.upload.onload=()=>result.textContent='Validando o arquivo…';
 xhr.onerror=xhr.ontimeout=()=>{result.textContent='Conexão interrompida. Confira a versão antes de tentar novamente.';el('upload').disabled=false};
 xhr.onload=()=>{
   result.textContent=xhr.responseText;
   if(xhr.status!==200){el('upload').disabled=false;return}
   let tries=0;const check=setInterval(async()=>{
     if(++tries>30){clearInterval(check);result.textContent='Confira a versão e o IP do repetidor pela serial.';return}
     const next=await otaInfo().catch(()=>null);
     if(next&&next.slot!==d.slot){clearInterval(check);location.reload()}
   },3000);
 };
 xhr.send(file);
};
</script>)HTML";

namespace trackerOta {
static const char marker[] = "MESHTALK:HELTEC-WIRELESS-TRACKER-V1:REPEATER:OTA1";
static const char build[] = __DATE__ " " __TIME__;
static SemaphoreHandle_t lock;
static char token[17];
static uint8_t allowed[32];
static uint32_t deadline;
static std::atomic<uint32_t> restartAt{0};
static AsyncWebServerRequest* owner;
static esp_ota_handle_t handle;
static const esp_partition_t* target;
static mbedtls_sha256_context sha;
static size_t written, matched;
static bool found, writing;
static const char* failure;

struct Guard {
  Guard() { xSemaphoreTake(lock, portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(lock); }
};
static bool ready() {
  return token[0] && (int32_t)(deadline - millis()) > 0;
}
static void cancel() {
  if (writing) esp_ota_abort(handle);
  writing = false;
  mbedtls_sha256_free(&sha);
  owner = nullptr;
  token[0] = 0;
}
static void body(AsyncWebServerRequest* req, uint8_t* data, size_t len, size_t index, size_t total) {
  if (!sameLan(req) || req->contentType() != "application/octet-stream") return;
  Guard guard;
  if (!index) {
    if (owner || restartAt || !ready() || req->header("X-MeshTalk-OTA") != token) return;
    token[0] = 0;
    owner = req;
    req->onDisconnect([req](){ Guard guard; if(owner == req) cancel(); });
    failure = nullptr;
    written = matched = 0;
    found = false;
    target = esp_ota_get_next_update_partition(nullptr);
    if (!target || target == esp_ota_get_running_partition() || total < 1024 ||
        total > target->size || total != req->contentLength() || !len || data[0] != 0xe9) {
      failure = "Arquivo inválido ou sem espaço na partição OTA."; return;
    }
    mbedtls_sha256_init(&sha);
    if (mbedtls_sha256_starts_ret(&sha, 0) ||
        esp_ota_begin(target, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK) {
      failure = "Falha ao iniciar a gravação."; return;
    }
    writing = true;
  }
  if (owner != req || failure) return;
  if (index != written || len > total - written ||
      mbedtls_sha256_update_ret(&sha, data, len) || esp_ota_write(handle, data, len) != ESP_OK) {
    failure = "Falha durante a gravação."; return;
  }
  // Marker is a compatibility check; the independently authorized digest is the trust boundary.
  for (size_t i=0; !found && i<len; ++i) {
    matched = data[i] == marker[matched] ? matched+1 : (data[i] == marker[0] ? 1 : 0);
    found = matched == sizeof(marker)-1;
  }
  written += len;
}
static void finish(AsyncWebServerRequest* req) {
  if (!localRequest(req)) return;
  Guard guard;
  if (owner != req) { req->send(403, "text/plain", "Autorização ausente, inválida ou expirada."); return; }
  uint8_t digest[32];
  if (!failure && (!writing || written != req->contentLength() ||
      mbedtls_sha256_finish_ret(&sha, digest) || memcmp(digest, allowed, 32)))
    failure = "SHA-256 diferente do autorizado ou envio incompleto.";
  if (!failure && !found) failure = "Firmware incompatível com o repetidor MeshTalk Tracker V1.";
  if (!failure) {
    writing = false; // esp_ota_end consumes the handle even on error
    if (esp_ota_end(handle) != ESP_OK) failure = "Imagem ESP32-S3 inválida.";
    else if (esp_ota_set_boot_partition(target) != ESP_OK) failure = "Falha ao selecionar partição.";
  }
  cancel();
  if (failure) { req->send(422, "text/plain; charset=utf-8", failure); return; }
  restartAt = millis() + 2500;
  req->send(200, "text/plain; charset=utf-8", "Firmware validado. Reiniciando o repetidor…");
}
} // namespace trackerOta

void trackerOtaCommand(const char* args, char* reply) {
  using namespace trackerOta;
  if (!lock) { strcpy(reply,"ERR: local monitor unavailable"); return; }
  Guard guard;
  if (!strcmp(args,"status")) {
    snprintf(reply, 140, "OTA %s | %s | %s", build, esp_ota_get_running_partition()->label,
             restartAt ? "reboot" : owner ? "upload" : ready() ? "ready" : "locked");
  } else if (restartAt) strcpy(reply,"ERR: reboot pending");
  else if (!strcmp(args,"cancel")) { cancel(); strcpy(reply,"OK - OTA locked"); }
  else if (owner) strcpy(reply,"ERR: OTA busy");
  else if (!strncmp(args,"allow ",6) && strlen(args+6)==64 && strspn(args+6,"0123456789abcdefABCDEF")==64) {
    mesh::Utils::fromHex(allowed,32,args+6);
    uint8_t random[8]; esp_fill_random(random,sizeof(random));
    mesh::Utils::toHex(token,random,sizeof(random));
    deadline = millis()+300000;
    snprintf(reply,100,"OTA: %s (5 min, one upload)", token);
  } else strcpy(reply,"ota allow SHA256 | ota status | ota cancel");
}

static void trackerOtaBegin() {
  using namespace trackerOta;
  lock = xSemaphoreCreateMutex();
  if (!lock) return;
  server.on("/api/ota", HTTP_GET, [](AsyncWebServerRequest* req) {
    if (!localRequest(req)) return;
    Guard guard;
    auto* next = esp_ota_get_next_update_partition(nullptr);
    JsonDocument doc;
    doc["build"]=build; doc["slot"]=esp_ota_get_running_partition()->label;
    doc["capacity"]=next ? next->size : 0; doc["ready"]=ready();
    String json; serializeJson(doc,json);
    auto* response=req->beginResponse(200,"application/json",json);
    response->addHeader("Cache-Control","no-store");
    req->send(response);
  });
  server.on("/api/ota", HTTP_POST, finish, nullptr, body);
}
static void trackerOtaLoop() {
  uint32_t at = trackerOta::restartAt.load();
  if (at && (int32_t)(millis()-at)>=0) ESP.restart();
}
