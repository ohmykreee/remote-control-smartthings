#include "portal_page.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "wifi_manager.h"

static void esc(char *dst, size_t size, const char *src)
{
    size_t o = 0;
    if (!dst || size == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    for (const char *p = src; *p && o + 8 < size; p++) {
        switch (*p) {
        case '&': memcpy(dst + o, "&amp;", 5); o += 5; break;
        case '<': memcpy(dst + o, "&lt;", 4); o += 4; break;
        case '>': memcpy(dst + o, "&gt;", 4); o += 4; break;
        case '"': memcpy(dst + o, "&quot;", 6); o += 6; break;
        case '\'': memcpy(dst + o, "&#39;", 5); o += 5; break;
        default: dst[o++] = *p; break;
        }
    }
    dst[o] = '\0';
}

static const char *kHead =
    "<!doctype html><html lang=zh><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1,viewport-fit=cover'>"
    "<meta name=theme-color content='#000000'>"
    "<title>RC Companion</title><style>"
    "*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}"
    "body{margin:0;background:#050607;color:#e8f6f3;font:15px/1.5 -apple-system,BlinkMacSystemFont,'Segoe UI',"
    "Roboto,'PingFang SC','Microsoft YaHei',sans-serif;padding:22px 18px 40px}"
    "header{display:flex;align-items:center;gap:10px;margin-bottom:4px}"
    ".dot{width:10px;height:10px;border-radius:50%;background:#2ee6c5;box-shadow:0 0 14px #2ee6c5}"
    "h1{font-size:19px;font-weight:600;margin:0;letter-spacing:.3px}"
    ".sub{color:#6f8f8a;font-size:12.5px;margin:2px 0 22px 20px;letter-spacing:.4px}"
    "section{background:#0b1112;border:1px solid #142a28;border-radius:16px;padding:16px;margin-bottom:14px}"
    ".lbl{font-size:11px;letter-spacing:1.4px;color:#4f8a80;margin:0 0 10px;text-transform:uppercase}"
    "input,select{width:100%;background:#070c0d;color:#e8f6f3;border:1px solid #1d3a36;border-radius:11px;"
    "padding:12px 13px;font-size:15px;margin-bottom:10px;outline:none}"
    "input:focus,select:focus{border-color:#2ee6c5}"
    ".row{display:flex;gap:9px}.row select{flex:1;margin-bottom:10px}.row button{flex:0 0 auto;margin-bottom:10px}"
    "button{background:#12211f;color:#bff5ea;border:1px solid #23514a;border-radius:11px;padding:12px 16px;"
    "font-size:14px;font-weight:500}"
    "button:active{background:#17332f}"
    ".primary{width:100%;background:linear-gradient(135deg,#2ee6c5,#22b8a4);color:#00201b;border:0;font-size:16px;"
    "font-weight:700;padding:15px;border-radius:14px;margin-top:6px}"
    ".chk{display:flex;align-items:center;gap:10px;color:#a9c9c3;font-size:14px;margin-bottom:10px}"
    ".chk input{width:20px;height:20px;margin:0;accent-color:#2ee6c5;flex:0 0 auto}"
    ".note{color:#4f716c;font-size:12px;margin:-4px 0 10px}"
    "#msg{min-height:20px;font-size:13px;color:#2ee6c5;margin:14px 0 0;text-align:center}"
    ".meta{color:#3f5c58;font-size:11.5px;text-align:center;margin-top:18px;line-height:1.8}"
    ".danger{color:#ff9b9b;border-color:#4a2222;background:#1a0f0f}"
    "</style><body><header><span class=dot></span><h1>RC Companion</h1></header>"
    "<p class=sub>圆形桌面副屏 · 主机设置</p>";

static const char *kScript =
    "<script>"
    "const $=id=>document.getElementById(id);"
    "const insecure=$('insecure');"
    "function syncVerify(){insecure.disabled=$('tls').value!=='1'}"
    "$('tls').addEventListener('change',syncVerify);syncVerify();"
    "async function scan(){const s=$('ssid');const cur=s.value;s.innerHTML='<option>扫描中...</option>';"
    "try{const r=await fetch('/scan');const a=await r.json();s.innerHTML='';"
    "if(!a.length){s.innerHTML='<option value=\"\">未发现网络</option>';return}"
    "a.forEach(n=>{const o=document.createElement('option');o.value=n.s;o.textContent=n.s+'  '+n.r+'dBm';"
    "if(n.s===cur)o.selected=true;s.appendChild(o)})}"
    "catch(e){s.innerHTML='<option value=\"\">扫描失败</option>'}}"
    "async function save(){const b={ssid:$('ssid').value.trim(),pass:$('pass').value,"
    "host:$('host').value.trim(),port:parseInt($('port').value,10)||38765,"
    "token:$('token').value.trim(),tls:$('tls').value==='1'?1:0,tlsverify:insecure.checked?0:1,"
    "bright:parseInt($('bright').value,10),autorot:$('rot').checked?1:0};"
    "if(!b.host){$('msg').textContent='请填写主机地址';return}"
    "$('msg').textContent='正在保存...';"
    "try{const r=await fetch('/save',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(b)});"
    "const j=await r.json();"
    "if(!j.ok){$('msg').textContent='保存失败：'+(j.error||'未知错误');return}"
    "$('msg').textContent=j.restart?'已保存，正在切换 Wi-Fi（新地址请看设备屏幕）':'已保存，正在重新连接';}"
    "catch(e){$('msg').textContent='保存失败：设备无响应'}}"
    "async function forget(){if(!confirm('忘记这个 Wi-Fi？设备会回到配网界面。'))return;"
    "$('msg').textContent='正在清除...';"
    "try{await fetch('/forget',{method:'POST'});$('msg').textContent='已清除，设备正在重启'}catch(e){}}"
    "</script>";

/** httpd_resp_sendstr_chunk() with an empty string sends the zero-length
 *  chunk, which is HTTP's end of body -- one blank field (an unset host or
 *  token) would cut the page short. Blank dynamic values are skipped. */
static void chunk(httpd_req_t *req, const char *text)
{
    if (!text || text[0] == '\0') return;
    httpd_resp_sendstr_chunk(req, text);
}

void portal_send_index(httpd_req_t *req)
{
    const app_config_t *cfg = config_get();
    char host[128], token[256], name[96];
    esc(host, sizeof(host), cfg->host);
    esc(token, sizeof(token), cfg->token);
    esc(name, sizeof(name), cfg->device_name);
    char ssid[128];
    esc(ssid, sizeof(ssid), wifi_manager_ssid());

    char buf[512];
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    chunk(req, kHead);

    snprintf(buf, sizeof(buf),
             "<section><p class=lbl>设备</p><p style='margin:0;color:#a9c9c3'>%s · %s<br>"
             "<span style='color:#4f716c;font-size:12.5px'>%s</span></p></section>",
             ssid[0] ? ssid : "未连接", wifi_manager_ip(), name);
    chunk(req, buf);

    chunk(req, "<section><p class=lbl>Wi-Fi 网络</p><div class=row><select id=ssid>");
    snprintf(buf, sizeof(buf), "<option value=\"%s\">%s</option>", ssid, ssid[0] ? ssid : "未连接");
    chunk(req, buf);
    chunk(req, "</select><button onclick=scan()>扫描</button></div>");
    chunk(req, "<input id=pass type=password autocomplete=off placeholder='Wi-Fi 密码（不改就留空）'>");
    chunk(req, "<p class=note>改 Wi-Fi 会立刻切换，设备的新地址会显示在屏幕上。</p></section>");

    chunk(req, "<section><p class=lbl>DSH 远程控制台</p>");
    chunk(req, "<input id=host placeholder='主机地址，如 192.168.1.10' value=\"");
    chunk(req, host);
    chunk(req, "\">");
    snprintf(buf, sizeof(buf), "<input id=port type=number inputmode=numeric placeholder='端口' value=%u>", cfg->port);
    chunk(req, buf);
    chunk(req, "<input id=token placeholder='访问令牌（可留空）' value=\"");
    chunk(req, token);
    chunk(req, "\"><select id=tls>");
    chunk(req, cfg->tls ? "<option value=1 selected>HTTPS（推荐）</option><option value=0>HTTP</option>"
                        : "<option value=1>HTTPS（推荐）</option><option value=0 selected>HTTP</option>");
    chunk(req, "</select>");
    snprintf(buf, sizeof(buf),
             "<label class=chk><input id=insecure type=checkbox %s> 忽略自签证书错误</label>"
             "<p class=note>本机 DSH 默认用自签证书，保持开启；换成受信任的证书再关掉它。</p></section>",
             cfg->tls_verify ? "" : "checked");
    chunk(req, buf);

    snprintf(buf, sizeof(buf),
             "<section><p class=lbl>屏幕</p><input id=bright type=range min=5 max=100 value=%u>"
             "<label class=chk><input id=rot type=checkbox %s> 自动旋转（陀螺仪）</label></section>",
             cfg->brightness, cfg->auto_rotate ? "checked" : "");
    chunk(req, buf);

    chunk(req, "<button class=primary onclick=save()>保存</button><p id=msg></p>");
    snprintf(buf, sizeof(buf),
             "<section style='margin-top:16px'><p class=lbl>配网</p>"
             "<p class=note style='margin:0 0 12px'>忘记后设备会回到屏幕配网；下拉面板第二页也有「换 Wi-Fi」入口。</p>"
             "<button class=danger onclick=forget()>忘记当前 Wi-Fi</button></section>"
             "<p class=meta>固件：RC Companion SmartThings<br>DSH：%s:%u%s</p></body></html>",
             cfg->host[0] ? cfg->host : "未设置", cfg->port, cfg->tls ? " · wss" : " · ws");
    chunk(req, buf);
    chunk(req, kScript);
    httpd_resp_sendstr_chunk(req, NULL);
}

void portal_send_scan(httpd_req_t *req)
{
    static wifi_ap_record_t records[16];
    const uint16_t count = wifi_manager_scan(records, 16);
    char out[1200];
    size_t len = 0;
    out[len++] = '[';
    bool first = true;
    for (uint16_t i = 0; i < count && len + 64 < sizeof(out); i++) {
        char name[100];
        esc(name, sizeof(name), (const char *)records[i].ssid);
        if (!name[0]) continue;
        len += (size_t)snprintf(out + len, sizeof(out) - len, "%s{\"s\":\"%s\",\"r\":%d}", first ? "" : ",", name,
                                records[i].rssi);
        first = false;
    }
    out[len++] = ']';
    out[len] = 0;
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_send(req, out, (ssize_t)len);
}
