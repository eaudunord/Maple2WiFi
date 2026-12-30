"""Chrome smoke test of the three real firmware assets with simulated device replies."""
import json
from pathlib import Path
from urllib.parse import parse_qs
from playwright.sync_api import sync_playwright


def strings(src):
    return ''.join(json.loads(x.rstrip(';')) for x in src.splitlines() if x.startswith('"'))


def main():
    fw = Path(__file__).resolve().parents[1] / 'firmware'
    html, app = (fw / 'setup_ui.h').read_text().split('static const char setup_js')
    assets = {'': strings(html), 'app.js': strings(app) + strings((fw / 'stock_page.h').read_text()),
              'ui2.js': strings((fw / 'setup_extra.h').read_text())}
    calls, errors = [], []

    def respond(route):
        r = route.request
        if r.method == 'GET':
            name = r.url.rsplit('/', 1)[1]
            return route.fulfill(body=assets.get(name, ''), content_type='application/javascript' if name else 'text/html')
        params = {k: v[0] for k, v in parse_qs(r.post_data).items()}
        calls.append(params)
        action = params['action']
        state = dict(host='192.0.2.42', interface='Wi-Fi', slot=0, capable=1, installed=0,
                     token='a'*32 if action == 'login' else '', card=1, fw=4, loader=1,
                     sources=[['eaudunord GitHub', 'https://example.org/', '', 1, 0, 1]],
                     profiles=[dict(ssid='486f6d65', used=1, lan=0, dns='192.0.2.1')])
        msg = {'srcscan':'Scanning', 'srcnetworks':'[[-56,"54657374"]]',
               'srccheck':'FW 5 0 0', 'srcloader':'LD 4 5 0', 'save':'Checking settings.'}
        route.fulfill(body=msg.get(action, json.dumps(state)), content_type='text/plain')

    with sync_playwright() as p:
        browser = p.chromium.launch(channel='chrome')
        page = browser.new_page(viewport={'width':390, 'height':850})
        page.set_default_timeout(3500)
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.route('**/*', respond)
        page.goto('http://192.0.2.42/')
        page.fill('#pin', '0123')
        page.press('#pin', 'Enter')
        page.click('#search')
        page.click('#cancel')
        page.click('#advanced')
        page.click('#check')
        page.get_by_text('Apply firmware 5').wait_for()
        page.click('#loader')
        assert page.get_by_text('Update firmware first').is_disabled()
        page.click('#add')
        page.fill('#nm', 'Local')
        page.fill('#url', 'http://192.0.2.2:8080')
        page.click('#ok')
        page.select_option('#p1','1')
        page.check('#a0')
        page.check('#dcnow')
        assert page.is_enabled('#dcemail')
        page.check('#dual')
        assert page.is_visible('#upload')
        page.uncheck('#dual')
        page.click('#normal')
        page.click('#search')
        page.check('#aps input')
        page.click('#ok')
        page.fill('#pw','sample-password')
        page.click('#ok')
        page.wait_for_function("document.getElementById('status').textContent==='Checking settings.'")
        assert calls[-1]['ssid']=='Test' and calls[-1]['prefs']=='16384|0;3|Local|http://192.0.2.2:8080/|;1|@||;'
        assert not errors, errors
        browser.close()
    print('Chrome mobile settings, login, search, cancel, updates, priority, dual boot, DCNow and save passed')


if __name__ == '__main__':
    main()
