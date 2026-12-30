"""Chrome smoke test of the real firmware assets with simulated device replies."""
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
              'ui2.js': strings((fw / 'setup_extra.h').read_text()), 'ui3.js': strings((fw / 'setup_trust.h').read_text())}
    calls, errors = [], []
    replies = {}

    def respond(route):
        r = route.request
        if r.method == 'GET':
            name = r.url.rsplit('/', 1)[1]
            return route.fulfill(body=assets.get(name, ''), content_type='application/javascript' if name else 'text/html')
        params = {k: v[0] for k, v in parse_qs(r.post_data).items()}
        calls.append(params)
        action = params['action']
        state = dict(host='192.168.0.73', debug=1, debughost='193.168.0.21', interface='Wi-Fi', slot=0, capable=1, installed=0,
                     token='a'*32 if action == 'login' else '', fwid='1'*32 if action=='login' else '', card=1, fw=4, loader=0, boot=4, origin=1,
                     sources=[['eaudunord GitHub', 'https://example.org/', '', 1, 0, 1]],
                     profiles=[dict(ssid='486f6d65', used=1, lan=0, dns='192.0.2.1')])
        msg = {'srcscan':'Scanning', 'srcnetworks':'[[-56,"54657374"]]',
               'srcinstall':'Downloading firmware 50% (368640/737280 bytes)',
               'srcstate':'Sector write or readback failed at 368640/737280 bytes. No restart.',
               'srccheck':'FW 5 0 0', 'srcloader':'LD 4 5 0', 'save':'Checking settings.'}
        route.fulfill(body=replies.get(action,msg.get(action, json.dumps(state))), content_type='text/plain')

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
        page.get_by_text('SD card (local)').wait_for()
        assert page.locator('#a1,#t1,#x1').count()==0
        assert page.is_visible('summary')
        page.click('#t0')
        assert page.is_checked('#trust0') and page.is_checked('#trust2')
        page.click('#cancel')
        page.route('**/*',lambda route: route.fulfill(body='FW 2148073558 0 0 5 1 abc def'),times=1)
        page.click('#check')
        page.get_by_text('Apply firmware 0.9.0-beta.1 + game loader 5').wait_for()
        assert 'changes publisher or channel' in page.inner_text('#offers')
        page.once('dialog',lambda dialog:dialog.dismiss())
        page.get_by_text('Apply firmware 0.9.0-beta.1 + game loader 5').click()
        assert not any(c['action']=='srcinstall' for c in calls)
        page.click('#check')
        assert 'Pico firmware 4 / Stored game loader none / Last Dreamcast boot used loader 4 (bundled)' in page.inner_text('#versions')
        page.once('dialog', lambda dialog: dialog.accept())
        page.get_by_text('Apply firmware 5').click()
        page.get_by_text('Downloading firmware 50%', exact=False).first.wait_for()
        page.wait_for_function("document.querySelector('#result').textContent.includes('Sector write')")
        assert [c for c in calls if c['action']=='srcinstall']==[dict(action='srcinstall',slot='0',token='a'*32)]
        assert calls[-1]['action']=='srcstate'
        page.once('dialog', lambda dialog: dialog.dismiss())
        page.get_by_text('Apply firmware 5').click()
        assert sum(c['action']=='srcinstall' for c in calls)==1
        page.route('**/*', lambda route: route.abort(), times=1)
        page.once('dialog', lambda dialog: dialog.accept())
        page.get_by_text('Apply firmware 5').click()
        page.wait_for_function("document.querySelector('#result').textContent.includes('No reply from Pico')")
        page.route('**/*', lambda route: route.fulfill(body='FW 6 0 0 5'), times=1)
        page.click('#check')
        messages=[]
        def confirm_pair(dialog):
            messages.append(dialog.message)
            dialog.dismiss()
        page.once('dialog',confirm_pair)
        page.get_by_text('Apply firmware 6 + game loader 5').click()
        assert 'required game loader 5 together' in messages[0]
        page.click('#loader')
        assert page.get_by_text('Update firmware first').is_disabled()
        page.click('#add')
        key='04'+'ab'*64
        source=dict(format=1,name='Local',description='A <b>test</b> feed',key=key,provides=['patches','loader','firmware'])
        replies.update(srcinfo='Checking source',srcread='SOURCE '+json.dumps(source))
        page.fill('#url', 'http://192.0.2.2:8080/source.json')
        page.click('#ok')
        page.wait_for_selector('#trustSource')
        assert calls[-2]['prefs']=='http://192.0.2.2:8080/'
        assert page.is_disabled('#ok') and not page.locator('#modal b').count()
        assert page.is_checked('#grant0') and not page.is_checked('#grant1') and not page.is_checked('#grant2')
        page.check('#grant1')
        page.check('#grant2')
        page.check('#trustSource')
        page.click('#ok')
        page.click('#t2')
        replies['srcread']='SOURCE '+json.dumps(dict(source,key='04'+'cd'*64))
        page.click('#ok')
        page.get_by_text('Publisher identity changed.',exact=True).wait_for()
        assert page.is_disabled('#ok') and not page.is_checked('#grant2')
        page.click('#cancel')
        page.click('#add')
        page.fill('#url','http://192.0.2.4/')
        replies['srcread']='SOURCE {}'
        page.click('#ok')
        page.get_by_text('Cannot read this source.',exact=False).wait_for()
        page.click('#cancel')
        replies.clear()
        page.select_option('#p2','1')
        page.select_option('#p2','2')
        page.uncheck('#e1')
        page.check('#a0')
        page.check('#dcnow')
        assert page.is_enabled('#dcemail')
        page.check('#dual')
        assert page.is_visible('#upload')
        page.uncheck('#dual')
        assert page.input_value('#debughost')=='193.168.0.21'
        page.fill('#debughost','192.168.0.21')
        page.click('#normal')
        page.click('#search')
        page.check('#aps input')
        page.click('#ok')
        page.fill('#pw','sample-password')
        page.click('#ok')
        page.wait_for_function("document.getElementById('status').textContent==='Checking settings.'")
        assert calls[-1]['debughost']=='192.168.0.21' and calls[-1]['debug']=='1'
        assert calls[-1]['ssid']=='Test' and calls[-1]['prefs']=='16384|0;!73|Local|http://192.0.2.2:8080/|'+key+';0|@sd||;1|@||;'
        assert calls[-1]['consent']=='10'
        assert not page.locator('#modal').is_visible()
        for command,button,reply,label in [
            ('srcinstall','Apply firmware 5','VERIFIED 5 0','Firmware 5'),
            ('srcinstall','Apply firmware 5 + game loader 3','VERIFIED 5 3','Firmware 5 + Game loader 3'),
            ('srcload','Apply game loader 3','VERIFIED 0 3','Game loader 3'),
            ('srcsdloader','Install from SD','VERIFIED 0 4','Game loader 4')]:
            replies.clear()
            replies.update(srccheck='FW 5 0 0 3' if '+' in button else 'FW 5 0 0',
                           srcloader='LD 3 0 0',srcstate=reply,srcack='Restarting')
            replies[command]='Checking signed SD loader' if command=='srcsdloader' else 'Downloading update'
            page.reload()
            page.fill('#pin','0123')
            page.press('#pin','Enter')
            page.click('#advanced')
            if command!='srcsdloader':
                page.click('#loader' if command=='srcload' else '#check')
            page.once('dialog',lambda dialog: dialog.accept())
            with page.expect_request(lambda q:q.method=='POST' and 'action=srcack' in q.post_data):
                page.get_by_text(button,exact=True).click()
            assert page.is_visible('#modal') and 'Update successful' in page.inner_text('#modal')
            assert label+' written and verified. The Pico is rebooting.' in page.inner_text('#modal')
            assert page.is_disabled('#check') and not page.locator('#offers button').count()
            page.click('#done')
            assert page.inner_text('#badge')=='Restarting'
        assert not errors, errors
        browser.close()
    print('Chrome mobile settings, login, search, cancel, updates, priority, dual boot, DCNow and save passed')


if __name__ == '__main__':
    main()
