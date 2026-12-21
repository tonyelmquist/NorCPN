/***************************************************************************
 *   Copyright (C) 2026 NorCPN contributors                                *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 2 of the License, or     *
 *   (at your option) any later version.                                   *
 **************************************************************************/

#include <thread>

#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif

#include "navutil.h"
#include "pypilot_client.h"

namespace pypilot {

namespace {

const char* const kHostKey = "/Settings/NorCPN/PypilotHost";
const unsigned short kPort = 23322;
const int kRetryMs = 5000;
const int kStaleMs = 5000;
/** While connected, the retry timer doubles as a watchdog: quiet for
 * kProbeMs and the watch is re-sent (pypilot answers with every watched
 * value); quiet for kDeadMs and the connection is treated as dead. A link
 * that vanishes without a FIN (Wi-Fi drop, tinypilot power loss) otherwise
 * never reports wxSOCKET_LOST and the client waits forever. */
const int kWatchdogMs = 5000;
const int kProbeMs = 10000;
const int kDeadMs = 30000;

/** Values the autopilot panel and rail chip use, with watch periods (s).
 * `true` means "every change". */
const char* const kWatch = R"({
  "ap.enabled": true, "ap.mode": true, "ap.modes": true,
  "ap.heading": 0.5, "ap.heading_command": 0.5,
  "ap.tack.state": true, "ap.tack.direction": true, "ap.tack.timeout": 1,
  "rudder.angle": 0.5, "rudder.source": true,
  "servo.voltage": 5, "servo.controller": true, "servo.flags": true,
  "servo.engaged": true, "imu.error": true, "imu.warning": true,
  "ap.version": true
})";

}  // namespace

Client& Client::Get() {
  static Client* instance = new Client();  // lives for the whole run
  return *instance;
}

Client::Client() : m_retry(this) {
  Bind(wxEVT_SOCKET, &Client::OnSocket, this);
  Bind(wxEVT_TIMER, &Client::OnRetry, this);
}

void Client::Start() {
  if (m_started) return;
  m_started = true;
  m_host = "localhost";
  if (pConfig && pConfig->Exists(kHostKey)) {
    pConfig->Read(kHostKey, &m_host);
    m_configured = true;
  }
  Connect();
}

void Client::SetHost(const wxString& host) {
  m_host = host.Strip(wxString::both);
  m_configured = true;
  if (pConfig) {
    pConfig->Write(kHostKey, m_host);
    pConfig->Flush();
  }
  m_started = true;
  Drop();
  m_retry.Stop();
  Connect();
}

void Client::Connect() {
  if (m_connecting || m_connected || m_host.IsEmpty()) return;
  m_connecting = true;
  unsigned gen = ++m_generation;
  std::string host = m_host.ToStdString();
  // Name lookup can block for seconds (mDNS, no network): do it off the GUI
  // thread and hand the address back.
  std::thread([this, gen, host]() {
    wxIPV4address addr;
    wxString ip;
    if (addr.Hostname(wxString(host))) ip = addr.IPAddress();
    CallAfter([this, gen, ip]() {
      if (gen != m_generation) return;  // host changed meanwhile
      if (ip.IsEmpty()) {
        m_connecting = false;
        m_retry.StartOnce(kRetryMs);
        return;
      }
      ConnectTo(ip);
    });
  }).detach();
}

void Client::ConnectTo(const wxString& ip) {
  wxIPV4address addr;
  addr.Hostname(ip);
  addr.Service(kPort);
  m_socket = new wxSocketClient(wxSOCKET_NOWAIT);
  m_socket->SetEventHandler(*this);
  m_socket->SetNotify(wxSOCKET_CONNECTION_FLAG | wxSOCKET_INPUT_FLAG |
                      wxSOCKET_LOST_FLAG);
  m_socket->Notify(true);
  m_socket->Connect(addr, false);
  // A connect to an unreachable host can hang for minutes before the
  // kernel gives up: give it kDeadMs, then start over.
  m_retry.StartOnce(kDeadMs);
}

void Client::Drop() {
  bool was = m_connected;
  m_retry.Stop();
  m_connected = false;
  m_connecting = false;
  ++m_generation;
  if (m_socket) {
    m_socket->Notify(false);
    m_socket->Destroy();
    m_socket = nullptr;
  }
  m_buffer.clear();
  m_values.clear();
  if (was) Notify();
}

void Client::OnSocket(wxSocketEvent& event) {
  if (event.GetSocket() != m_socket) return;
  switch (event.GetSocketEvent()) {
    case wxSOCKET_CONNECTION: {
      m_connecting = false;
      m_connected = true;
      m_lastData = wxGetLocalTimeMillis();
      SendWatch();
      m_retry.Start(kWatchdogMs);
      Notify();
      break;
    }
    case wxSOCKET_INPUT:
      ReadLines();
      break;
    case wxSOCKET_LOST:
    default:
      Drop();
      m_retry.StartOnce(kRetryMs);
      break;
  }
}

void Client::SendWatch() {
  if (!m_socket) return;
  nlohmann::json watch = nlohmann::json::parse(kWatch);
  std::string line = "watch=" + watch.dump() + "\n";
  m_socket->Write(line.data(), line.size());
}

void Client::OnRetry(wxTimerEvent&) {
  if (!m_connected) {
    if (m_socket) Drop();  // connect attempt timed out
    Connect();
    return;
  }
  long quiet = (wxGetLocalTimeMillis() - m_lastData).ToLong();
  if (quiet > kDeadMs) {
    Drop();
    Connect();
  } else if (quiet > kProbeMs) {
    SendWatch();
  }
}

void Client::ReadLines() {
  char buf[4096];
  bool changed = false;
  while (m_socket) {
    m_socket->Read(buf, sizeof(buf));
    size_t n = m_socket->LastReadCount();
    if (n == 0) break;
    m_buffer.append(buf, n);
    if (n < sizeof(buf)) break;
  }
  size_t eol;
  while ((eol = m_buffer.find('\n')) != std::string::npos) {
    std::string line = m_buffer.substr(0, eol);
    m_buffer.erase(0, eol + 1);
    size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string name = line.substr(0, eq);
    if (name == "values") continue;  // the server's catalogue; not needed
    try {
      m_values[name] = nlohmann::json::parse(line.substr(eq + 1));
      changed = true;
    } catch (const std::exception&) {
      // Malformed value: skip it rather than drop the connection.
    }
  }
  // Guard against a server that never sends a newline.
  if (m_buffer.size() > 1 << 20) m_buffer.clear();
  if (changed) {
    m_lastData = wxGetLocalTimeMillis();
    Notify();
  }
}

bool Client::HasData() const {
  return m_connected && !m_values.empty() &&
         (wxGetLocalTimeMillis() - m_lastData).ToLong() < kStaleMs;
}

const nlohmann::json* Client::Value(const std::string& name) const {
  auto it = m_values.find(name);
  return it == m_values.end() ? nullptr : &it->second;
}

bool Client::IsNumber(const std::string& name) const {
  const nlohmann::json* v = Value(name);
  return v && v->is_number();
}

double Client::GetNumber(const std::string& name, double fallback) const {
  const nlohmann::json* v = Value(name);
  return v && v->is_number() ? v->get<double>() : fallback;
}

bool Client::GetBool(const std::string& name, bool fallback) const {
  const nlohmann::json* v = Value(name);
  return v && v->is_boolean() ? v->get<bool>() : fallback;
}

std::string Client::GetString(const std::string& name,
                           const std::string& fallback) const {
  const nlohmann::json* v = Value(name);
  return v && v->is_string() ? v->get<std::string>() : fallback;
}

void Client::Set(const std::string& name, const nlohmann::json& value) {
  if (!m_connected || !m_socket) return;
  std::string line = name + "=" + value.dump() + "\n";
  m_socket->Write(line.data(), line.size());
}

int Client::AddListener(std::function<void()> fn) {
  int id = m_nextListener++;
  m_listeners[id] = std::move(fn);
  return id;
}

void Client::RemoveListener(int id) { m_listeners.erase(id); }

void Client::Notify() {
  // Copy: a listener may add or remove listeners.
  auto listeners = m_listeners;
  for (auto& l : listeners) l.second();
}

}  // namespace pypilot
