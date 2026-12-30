// Included after TrackerOta.inc. Serialize uploads and broker changes with the
// same guard. Only an independently authorized host:port can receive credentials.
static const char mqttPanel[] PROGMEM = R"HTML(
<section class="card" style="margin-top:20px">
<h2>Servidor MQTT</h2>
<p id="brokerActive">Consultando o repetidor…</p>
<p>Se o broker roda no Home Assistant, use o IP dele e a porta MQTT, não a porta 8123.
O usuário e a senha salvos serão usados no novo endereço.</p>
<form id="brokerForm">
<label>IPv4 privado <input id="brokerHost" maxlength="15" required placeholder="IP do broker" inputmode="decimal"></label>
<label>Porta <input id="brokerPort" type="number" min="1" max="65535" required value="1883" style="width:85px"></label>
<p>Confira o destino e envie este comando no console administrativo do Heltec pelo MeshCore ou USB:</p>
<code id="brokerCmd" style="user-select:all;color:#82dec8"></code>
<p><label>Código de uso único <input id="brokerCode" autocomplete="off" required maxlength="16" pattern="[a-fA-F0-9]{16}" size="18"></label></p>
<button id="brokerSave" disabled>Salvar e reiniciar</button>
<p id="brokerResult" role="status"></p>
</form></section>
<script>
(()=>{
 const id=s=>document.getElementById(s),host=id('brokerHost'),port=id('brokerPort'),code=id('brokerCode'),
 save=id('brokerSave'),result=id('brokerResult'),current=id('brokerActive');
 let active='',busy=false,edited=false;
 function update(){
  const ip=host.value.trim(),n=Number(port.value),a=ip.split('.').map(Number);
  const valid=a.length===4&&a.join('.')===ip&&a.every(x=>Number.isInteger(x)&&x>=0&&x<=255)&&
   (a[0]===10||(a[0]===172&&a[1]>=16&&a[1]<=31)||(a[0]===192&&a[1]===168))&&
   Number.isInteger(n)&&n>0&&n<=65535;
  const change=valid&&ip+':'+n!==active;
  id('brokerCmd').textContent=change?'mqtt allow '+ip+' '+n:valid?'Informe o novo destino acima.':'Use um IPv4 privado e uma porta de 1 a 65535.';
  save.disabled=busy||!change||!active;
 }
 async function read(){
  try{
   const r=await fetch('/api/mqtt',{cache:'no-store'});if(!r.ok)throw Error();
   const d=await r.json();active=d.host+':'+d.port;
   current.textContent='Em uso: '+(d.host?active:'não configurado')+' · '+(d.connected?'conectado':'desconectado');
   if(!edited){host.value=d.host;port.value=d.port}
   update();
  }catch(e){current.textContent='Sem comunicação com o repetidor.';active='';save.disabled=true}
 }
 host.oninput=port.oninput=()=>{edited=true;code.value='';update()};
 id('brokerForm').onsubmit=async e=>{
  e.preventDefault();update();if(save.disabled)return;
  const dest=host.value.trim()+':'+Number(port.value);
  if(!confirm('Usar as credenciais MQTT salvas em '+dest+' e reiniciar o repetidor?'))return;
  busy=true;save.disabled=true;result.textContent='Salvando…';
  try{
   const response=await fetch('/api/mqtt',{method:'POST',headers:{'X-MeshTalk-MQTT':code.value.toUpperCase(),'X-MeshTalk-Endpoint':dest}});
   result.textContent=await response.text();
   if(response.ok){clearInterval(refresh);setTimeout(()=>location.reload(),12000);return}
  }catch(e){result.textContent='Sem resposta. Confira mqtt status antes de repetir.'}
  finally{code.value=''}
  busy=false;update();
 };
 read();const refresh=setInterval(()=>{if(!busy)read()},10000);
})();
</script>)HTML";

namespace trackerMqtt {
static char code[17] = {};
static String destination;
static uint32_t expires;
static bool valid() { return code[0] && (int32_t)(expires-millis()) > 0; }

static bool parse(const String& value, char separator, String& host, uint16_t& port) {
  int split = value.indexOf(separator);
  if (split < 7 || split > 15 || value.length() > 21) return false;
  String address = value.substring(0,split), number = value.substring(split+1);
  IPAddress ip;
  if (!ip.fromString(address) || ip.toString()!=address || !privateAddress(address) ||
      !number.length() || number.length()>5 || strspn(number.c_str(),"0123456789")!=number.length()) return false;
  long n = number.toInt();
  if (n<1 || n>65535) return false;
  host=address; port=(uint16_t)n;
  return true;
}
} // namespace trackerMqtt

static void trackerMqttLoad() {
  // One atomic NVS value prevents a mixed host/port after power failure.
  trackerMqtt::parse(savedString("mqtt-endpoint"), ':', broker, brokerPort);
}

void trackerMqttCommand(const char* args, char* reply) {
  using namespace trackerMqtt;
  if (!trackerOta::lock) { strcpy(reply,"ERR: local monitor unavailable"); return; }
  trackerOta::Guard guard;
  if (!strcmp(args,"status")) {
    snprintf(reply,140,"MQTT %s:%u %s | WiFi IP %s | %s",broker.isEmpty()?"off":broker.c_str(),brokerPort,
      connected.load()?"up":"down",WiFi.localIP().toString().c_str(),
      trackerOta::restartAt ? "reboot" : valid() ? "ready" : "locked");
  } else if (!strcmp(args,"cancel")) {
    code[0]=0;
    strcpy(reply,"OK - MQTT locked");
  } else if (!strncmp(args,"allow ",6)) {
    String ip; uint16_t port;
    if (trackerOta::restartAt || trackerOta::owner || trackerOta::ready()) {
      strcpy(reply,"ERR: OTA busy or reboot pending"); return;
    }
    if (!parse(args+6,' ',ip,port)) { strcpy(reply,"ERR: mqtt allow PRIVATE_IPV4 PORT"); return; }
    if (ip==broker && port==brokerPort) { strcpy(reply,"ERR: already in use"); return; }
    destination=ip+":"+String(port);
    uint8_t bytes[8]; esp_fill_random(bytes,sizeof(bytes));
    mesh::Utils::toHex(code,bytes,sizeof(bytes));
    expires=millis()+300000;
    snprintf(reply,130,"MQTT %s: %s (5 min, one change)",destination.c_str(),code);
  } else strcpy(reply,"mqtt status | mqtt allow IP PORT | mqtt cancel");
}

static void trackerMqttBegin() {
  if (!trackerOta::lock) return;
  server.on("/api/mqtt",HTTP_GET,[](AsyncWebServerRequest* req){
    if (!localRequest(req)) return;
    JsonDocument doc;
    doc["host"]=broker;
    doc["port"]=brokerPort;
    doc["connected"]=connected.load();
    String json; serializeJson(doc,json);
    auto* response=req->beginResponse(200,"application/json",json);
    response->addHeader("Cache-Control","no-store");
    req->send(response);
  });
  server.on("/api/mqtt",HTTP_POST,[](AsyncWebServerRequest* req){
    if (!localRequest(req)) return;
    trackerOta::Guard guard;
    if (trackerOta::restartAt || trackerOta::owner || trackerOta::ready()) {
      req->send(409,"text/plain","OTA em andamento ou reinicio pendente."); return;
    }
    if (!trackerMqtt::valid() || req->header("X-MeshTalk-MQTT")!=trackerMqtt::code ||
        req->header("X-MeshTalk-Endpoint")!=trackerMqtt::destination) {
      req->send(403,"text/plain; charset=utf-8","Autorize o mesmo IP e porta no console e confira o código."); return;
    }
    trackerMqtt::code[0]=0;
    if (!prefs.putString("mqtt-endpoint",trackerMqtt::destination) ||
        savedString("mqtt-endpoint")!=trackerMqtt::destination) {
      req->send(500,"text/plain; charset=utf-8","Erro ao salvar o destino. Confira mqtt status."); return;
    }
    trackerOta::restartAt=millis()+2500;
    req->send(200,"text/plain; charset=utf-8","Destino salvo. Reiniciando… Confira a conexão MQTT após a reconexão.");
  });
}
