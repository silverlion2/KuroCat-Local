from pathlib import Path
import argparse
import re

root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser()
parser.add_argument('--imports',type=Path)
args=parser.parse_args()
sources='\n'.join(p.read_text(encoding='utf-8') for p in (root/'windows/src').glob('*.?pp'))
for pattern in [r'(?i)https?://', r'\b(?:WinHttp\w*|InternetOpen\w*|URLDownload\w*|WSAStartup|socket|connect|listen|bind|CreateProcess\w*|ShellExecuteEx\w*)\s*\(',r'\b(?:TodayKeys|StatsDay|saveStatsToRegistry|loadStatsFromRegistry|SuppressAutoUpdatePrompt)\b']:
    assert not re.search(pattern,sources),f'Forbidden runtime capability: {pattern}'
engine=(root/'windows/src/InputEngine.hpp').read_text(encoding='utf-8')
for pattern in [r'\bmapRawInputKey\s*\(',r'\.(?:VKey|MakeCode|scanCode|vkCode)\b',r'\b(?:SetWindowsHookEx\w*|KBDLLHOOKSTRUCT|recentKeyTimes_|rawKeys_|asyncKeys_|rawKeyDownTime_)\b']:
    assert not re.search(pattern,engine),f'Real key state/history reintroduced: {pattern}'
if args.imports:
    imports=args.imports.read_text(encoding='utf-8',errors='replace').lower()
    for dll in ['winhttp.dll','wininet.dll','ws2_32.dll','urlmon.dll','webview2loader.dll']:
        assert dll not in imports,f'Network library linked: {dll}'
print('PASS: local Windows source policy'+(' and PE network-import policy' if args.imports else ''))
