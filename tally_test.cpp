/*
 * tally_test - tally の要件テスト
 *
 * spec.md の要件ごとに、終了コード、標準出力、標準エラー出力を確かめる。
 * レジストリは一時キーへ差し替え、WASAPI は偽物に置き換えるため、実行中の PC の使用状況に左右されない。
 *
 * 【終了コード】
 *   0: すべて成功
 *   1: 失敗あり
 */

#include <windows.h>
#include <mmdeviceapi.h>
#include <audiopolicy.h>
#include <cstring>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// 録音セッションの設定
struct FakeSession {
    AudioSessionState state = AudioSessionStateActive;
    bool systemSounds = false;
    DWORD pid = 0;
    bool broken = false;
};

// 録音デバイスの設定
struct FakeDevice {
    std::vector<FakeSession> sessions;
    bool broken = false;
};

// WASAPI の応答の設定
struct FakeAudio {
    HRESULT initialize = S_OK;
    HRESULT createEnumerator = S_OK;
    HRESULT enumEndpoints = S_OK;
    std::vector<FakeDevice> devices;
    int calls = 0;
};

FakeAudio g_audio;

// 参照カウントで自身を解放する COM オブジェクトの共通部
template<class Interface>
class FakeUnknown : public Interface {
public:
    virtual ~FakeUnknown() = default;
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG refs = --refs_;
        if (refs == 0) delete this;
        return refs;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void**) override { return E_NOINTERFACE; }

private:
    ULONG refs_ = 1;
};

// 録音セッションの偽物
class FakeSessionControl : public FakeUnknown<IAudioSessionControl2> {
public:
    explicit FakeSessionControl(const FakeSession& session) : session_(session) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** out) override {
        AddRef();
        *out = static_cast<IAudioSessionControl2*>(this);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetState(AudioSessionState* state) override {
        *state = session_.state;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetProcessId(DWORD* pid) override {
        *pid = session_.pid;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE IsSystemSoundsSession() override {
        return session_.systemSounds ? S_OK : S_FALSE;
    }
    HRESULT STDMETHODCALLTYPE GetDisplayName(LPWSTR*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetDisplayName(LPCWSTR, LPCGUID) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetIconPath(LPWSTR*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetIconPath(LPCWSTR, LPCGUID) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetGroupingParam(GUID*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetGroupingParam(LPCGUID, LPCGUID) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterAudioSessionNotification(IAudioSessionEvents*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnregisterAudioSessionNotification(IAudioSessionEvents*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetSessionIdentifier(LPWSTR*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetSessionInstanceIdentifier(LPWSTR*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE SetDuckingPreference(BOOL) override { return E_NOTIMPL; }

private:
    FakeSession session_;
};

// 録音セッション一覧の偽物
class FakeSessionEnumerator : public FakeUnknown<IAudioSessionEnumerator> {
public:
    explicit FakeSessionEnumerator(const FakeDevice& device) : device_(device) {}
    HRESULT STDMETHODCALLTYPE GetCount(int* count) override {
        *count = static_cast<int>(device_.sessions.size());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetSession(int index, IAudioSessionControl** out) override {
        const FakeSession& session = device_.sessions[index];
        if (session.broken) return E_FAIL;
        *out = new FakeSessionControl(session);
        return S_OK;
    }

private:
    FakeDevice device_;
};

// セッション管理の偽物
class FakeSessionManager : public FakeUnknown<IAudioSessionManager2> {
public:
    explicit FakeSessionManager(const FakeDevice& device) : device_(device) {}
    HRESULT STDMETHODCALLTYPE GetSessionEnumerator(IAudioSessionEnumerator** out) override {
        *out = new FakeSessionEnumerator(device_);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetAudioSessionControl(LPCGUID, DWORD, IAudioSessionControl**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetSimpleAudioVolume(LPCGUID, DWORD, ISimpleAudioVolume**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterSessionNotification(IAudioSessionNotification*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnregisterSessionNotification(IAudioSessionNotification*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterDuckNotification(LPCWSTR, IAudioVolumeDuckNotification*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnregisterDuckNotification(IAudioVolumeDuckNotification*) override { return E_NOTIMPL; }

private:
    FakeDevice device_;
};

// 録音デバイスの偽物
class FakeMMDevice : public FakeUnknown<IMMDevice> {
public:
    explicit FakeMMDevice(const FakeDevice& device) : device_(device) {}
    HRESULT STDMETHODCALLTYPE Activate(REFIID, DWORD, PROPVARIANT*, void** out) override {
        if (device_.broken) return E_FAIL;
        *out = static_cast<IAudioSessionManager2*>(new FakeSessionManager(device_));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE OpenPropertyStore(DWORD, IPropertyStore**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetId(LPWSTR*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetState(DWORD*) override { return E_NOTIMPL; }

private:
    FakeDevice device_;
};

// 録音デバイス一覧の偽物
class FakeDeviceCollection : public FakeUnknown<IMMDeviceCollection> {
public:
    HRESULT STDMETHODCALLTYPE GetCount(UINT* count) override {
        *count = static_cast<UINT>(g_audio.devices.size());
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Item(UINT index, IMMDevice** out) override {
        *out = new FakeMMDevice(g_audio.devices[index]);
        return S_OK;
    }
};

// デバイス列挙の偽物
class FakeDeviceEnumerator : public FakeUnknown<IMMDeviceEnumerator> {
public:
    HRESULT STDMETHODCALLTYPE EnumAudioEndpoints(EDataFlow flow, DWORD, IMMDeviceCollection** out) override {
        if (flow != eCapture) return E_INVALIDARG;
        if (FAILED(g_audio.enumEndpoints)) return g_audio.enumEndpoints;
        *out = new FakeDeviceCollection();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDefaultAudioEndpoint(EDataFlow, ERole, IMMDevice**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDevice(LPCWSTR, IMMDevice**) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterEndpointNotificationCallback(IMMNotificationClient*) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE UnregisterEndpointNotificationCallback(IMMNotificationClient*) override { return E_NOTIMPL; }
};

// COM 初期化の偽物
HRESULT FakeCoInitializeEx(void*, DWORD) {
    g_audio.calls++;
    return g_audio.initialize;
}

// COM 終了の偽物
void FakeCoUninitialize() {}

// COM オブジェクト生成の偽物
HRESULT FakeCoCreateInstance(REFCLSID, IUnknown*, DWORD, REFIID, void** out) {
    if (FAILED(g_audio.createEnumerator)) return g_audio.createEnumerator;
    *out = static_cast<IMMDeviceEnumerator*>(new FakeDeviceEnumerator());
    return S_OK;
}

#define CoInitializeEx FakeCoInitializeEx
#define CoUninitialize FakeCoUninitialize
#define CoCreateInstance FakeCoCreateInstance
#define main TallyMain
#include "tally.cpp"
#undef main
#undef CoCreateInstance
#undef CoUninitialize
#undef CoInitializeEx

const std::string CONSENT_STORE = "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\CapabilityAccessManager\\ConsentStore\\";
const std::string TEAMS = "NonPackaged\\C:#Apps#Teams.exe";
const std::string CAMERA_APP = "Example.Camera_abc123";

std::string g_testRoot;
int g_failures = 0;

// 検査が偽のときに失敗を記録
void Check(bool ok, const std::string& what) {
    if (ok) return;
    g_failures++;
    std::cerr << "    NG: " << what << std::endl;
}

// テスト用レジストリでのキーの作成
HKEY CreateKey(const std::string& path) {
    HKEY key = nullptr;
    LONG result = RegCreateKeyExA(HKEY_CURRENT_USER, path.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &key, nullptr);
    Check(result == ERROR_SUCCESS, "テスト用キーの作成: " + path);
    return key;
}

// アプリの利用記録の追加
void AddRecord(const std::string& device, const std::string& app, DWORD64 stopTime) {
    HKEY key = CreateKey(CONSENT_STORE + device + "\\" + app);
    RegSetValueExA(key, "LastUsedTimeStop", 0, REG_QWORD, reinterpret_cast<const BYTE*>(&stopTime), sizeof(stopTime));
    RegCloseKey(key);
}

// 実行結果
struct Result {
    int code;
    std::string out;
    std::string err;
};

// 引数を渡した tally の実行
Result Run(std::vector<std::string> args = {}) {
    args.insert(args.begin(), "tally");
    std::vector<char*> argv;
    for (std::string& arg : args) argv.push_back(&arg[0]);

    std::ostringstream out;
    std::ostringstream err;
    std::streambuf* savedOut = std::cout.rdbuf(out.rdbuf());
    std::streambuf* savedErr = std::cerr.rdbuf(err.rdbuf());
    int code = TallyMain(static_cast<int>(argv.size()), argv.data());
    std::cout.rdbuf(savedOut);
    std::cerr.rdbuf(savedErr);
    return {code, out.str(), err.str()};
}

// 部分文字列の有無
bool Contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

// 使用中の結果であることの検査
void CheckMeeting(const Result& r) {
    Check(r.code == 0, "終了コードが 0");
    Check(r.out == "meeting\n", "標準出力が meeting");
}

// 未使用の結果であることの検査
void CheckIdle(const Result& r) {
    Check(r.code == 1, "終了コードが 1");
    Check(r.out == "idle\n", "標準出力が idle");
}

// 1 件のテスト
struct TestCase {
    std::string name;
    std::function<void()> body;
};

const std::vector<TestCase> TESTS = {
    {"DET-1 デスクトップアプリのマイク使用を検出", [] {
        AddRecord("microphone", TEAMS, 0);
        CheckMeeting(Run());
    }},
    {"DET-1 パッケージアプリのカメラ使用を検出", [] {
        AddRecord("webcam", CAMERA_APP, 0);
        CheckMeeting(Run());
    }},
    {"DET-1 使用を終えたアプリに続く使用中のアプリを検出", [] {
        AddRecord("webcam", "NonPackaged\\C:#Apps#A.exe", 133000000000000000);
        AddRecord("webcam", "NonPackaged\\C:#Apps#B.exe", 0);
        CheckMeeting(Run());
    }},
    {"DET-2 使用を終えたアプリだけなら未使用", [] {
        AddRecord("microphone", TEAMS, 133000000000000000);
        AddRecord("webcam", CAMERA_APP, 133000000000000000);
        CheckIdle(Run());
    }},
    {"DET-3 利用記録にない録音セッションを検出", [] {
        g_audio.devices = {{{{AudioSessionStateInactive}, {AudioSessionStateActive}}}};
        CheckMeeting(Run());
    }},
    {"DET-3 動いていない録音セッションだけなら未使用", [] {
        g_audio.devices = {{{{AudioSessionStateInactive}, {AudioSessionStateExpired}}}};
        CheckIdle(Run());
    }},
    {"DET-4 システムサウンドの録音セッションを除外", [] {
        g_audio.devices = {{{{AudioSessionStateActive, true}}}};
        CheckIdle(Run());
    }},
    {"DET-5 利用記録でマイクを検出したら録音セッションを調べない", [] {
        AddRecord("microphone", TEAMS, 0);
        CheckMeeting(Run());
        Check(g_audio.calls == 0, "録音セッションを調べない");
    }},
    {"OUT-1 マイクとカメラの両方が使用中", [] {
        AddRecord("microphone", TEAMS, 0);
        AddRecord("webcam", TEAMS, 0);
        CheckMeeting(Run());
    }},
    {"OUT-2 どちらも使用中でない", [] {
        CheckIdle(Run());
    }},
    {"OPT-1 使用中のデバイスとアプリを出力", [] {
        AddRecord("microphone", TEAMS, 0);
        AddRecord("webcam", CAMERA_APP, 0);
        Result r = Run({"--verbose"});
        CheckMeeting(r);
        Check(Contains(r.err, "Device in use: microphone by " + TEAMS + "\n"), "マイクの行");
        Check(Contains(r.err, "Device in use: webcam by " + CAMERA_APP + "\n"), "カメラの行");
    }},
    {"OPT-2 デバイスごとの判定結果を出力", [] {
        AddRecord("webcam", TEAMS, 0);
        Result r = Run({"--verbose"});
        Check(Contains(r.err, "Microphone in use: NO\nCamera in use: YES\n"), "カメラだけ YES");
        AddRecord("microphone", TEAMS, 0);
        AddRecord("webcam", TEAMS, 1);
        r = Run({"--verbose"});
        Check(Contains(r.err, "Microphone in use: YES\nCamera in use: NO\n"), "マイクだけ YES");
    }},
    {"OPT-3 録音セッションのプロセス ID を出力", [] {
        g_audio.devices = {{{{AudioSessionStateActive, false, 4321}}}};
        Result r = Run({"--verbose"});
        CheckMeeting(r);
        Check(r.err.rfind("WASAPI: ", 0) == 0, "WASAPI: で始まる行");
        Check(Contains(r.err, "4321"), "プロセス ID");
    }},
    {"OPT-4 --verbose がなければ標準エラー出力は空", [] {
        AddRecord("webcam", TEAMS, 0);
        g_audio.devices = {{{{AudioSessionStateActive}}}};
        Check(Run().err.empty(), "検出時に空");
        g_audio.initialize = E_FAIL;
        Check(Run().err.empty(), "失敗時に空");
    }},
    {"OPT-5 ヘルプを出力して判定しない", [] {
        AddRecord("microphone", TEAMS, 1);
        for (const char* option : {"--help", "-h"}) {
            Result r = Run({option});
            Check(r.code == 0, "終了コードが 0");
            Check(Contains(r.out, "Usage: tally"), "使い方");
            Check(!Contains(r.out, "idle\n"), "判定結果を出力しない");
        }
        Check(g_audio.calls == 0, "録音セッションを調べない");
    }},
    {"OPT-6 不明な引数を無視", [] {
        AddRecord("microphone", TEAMS, 0);
        CheckMeeting(Run({"--unknown", "value"}));
    }},
    {"ERR-1 マイクの利用記録がなくてもカメラを判定", [] {
        AddRecord("webcam", TEAMS, 0);
        Result r = Run({"--verbose"});
        CheckMeeting(r);
        Check(Contains(r.err, "Microphone in use: NO\n"), "マイクは未使用");
    }},
    {"ERR-2 読めない記録を飛ばして残りを判定", [] {
        RegCloseKey(CreateKey(CONSENT_STORE + "webcam\\NonPackaged\\C:#Apps#A.exe"));
        HKEY key = CreateKey(CONSENT_STORE + "webcam\\NonPackaged\\C:#Apps#B.exe");
        const DWORD wrongType = 0;
        RegSetValueExA(key, "LastUsedTimeStop", 0, REG_DWORD, reinterpret_cast<const BYTE*>(&wrongType), sizeof(wrongType));
        RegCloseKey(key);
        CheckIdle(Run());
        AddRecord("webcam", "NonPackaged\\C:#Apps#C.exe", 0);
        CheckMeeting(Run());
    }},
    {"ERR-3 録音セッションを調べられなければマイク未使用", [] {
        g_audio.devices = {{{{AudioSessionStateActive}}}};
        HRESULT* const failures[] = {&g_audio.initialize, &g_audio.createEnumerator, &g_audio.enumEndpoints};
        for (HRESULT* failure : failures) {
            *failure = E_FAIL;
            CheckIdle(Run());
            *failure = S_OK;
        }
    }},
    {"ERR-4 調べられないデバイスとセッションを飛ばす", [] {
        FakeDevice brokenDevice;
        brokenDevice.broken = true;
        FakeSession brokenSession;
        brokenSession.broken = true;
        g_audio.devices = {brokenDevice, {{brokenSession}}};
        CheckIdle(Run());
        g_audio.devices = {brokenDevice, {{brokenSession, FakeSession{}}}};
        CheckMeeting(Run());
    }},
    {"ERR-5 録音セッションを調べられない理由を出力", [] {
        HRESULT* const failures[] = {&g_audio.initialize, &g_audio.createEnumerator, &g_audio.enumEndpoints};
        for (HRESULT* failure : failures) {
            *failure = E_FAIL;
            Check(Run({"--verbose"}).err.rfind("WASAPI: ", 0) == 0, "WASAPI: で始まる行");
            *failure = S_OK;
        }
    }},
};

// 空の一時レジストリを使うテスト 1 件の実行
bool RunTest(const TestCase& test) {
    RegDeleteTreeA(HKEY_CURRENT_USER, g_testRoot.c_str());
    HKEY root = nullptr;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, g_testRoot.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &root, nullptr) != ERROR_SUCCESS) {
        std::cerr << "一時キーを作成できない: " << g_testRoot << std::endl;
        return false;
    }
    if (RegOverridePredefKey(HKEY_CURRENT_USER, root) != ERROR_SUCCESS) {
        std::cerr << "レジストリを差し替えられない" << std::endl;
        RegCloseKey(root);
        return false;
    }

    g_audio = FakeAudio();
    int before = g_failures;
    test.body();

    RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
    RegCloseKey(root);
    RegDeleteTreeA(HKEY_CURRENT_USER, g_testRoot.c_str());

    bool ok = g_failures == before;
    std::cout << (ok ? "OK " : "NG ") << test.name << std::endl;
    return ok;
}

// 全テストの実行
int main() {
    const UINT savedCodePage = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);
    g_testRoot = "Software\\tally-test-" + std::to_string(GetCurrentProcessId());

    int failed = 0;
    for (const TestCase& test : TESTS) {
        if (!RunTest(test)) failed++;
    }
    std::cout << TESTS.size() - failed << " / " << TESTS.size() << " 件成功" << std::endl;
    SetConsoleOutputCP(savedCodePage);
    return failed == 0 ? 0 : 1;
}
