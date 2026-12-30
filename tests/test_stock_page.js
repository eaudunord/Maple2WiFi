// Run with Node and the reviewed vendor UF2. Exercise the actual embedded JS.
const fs=require('fs'),vm=require('vm'),assert=require('assert/strict'),crypto=require('crypto');
function strings(src){
    return src.split(/\r?\n/).filter(x=>x.startsWith('"')).map(x=>JSON.parse(x.replace(/;$/,''))).join('');
}
const ui=fs.readFileSync(__dirname+'/../firmware/setup_ui.h','ascii');
const html=strings(ui.split('static const char setup_js')[0]);
const script=strings(ui.split('static const char setup_js')[1])+strings(fs.readFileSync(__dirname+'/../firmware/stock_page.h','ascii'));
const extra=strings(fs.readFileSync(__dirname+'/../firmware/setup_extra.h','ascii'));
const token='0123456789abcdef'.repeat(2);
assert.equal(html.match(/Save and restart/g).length,1);
assert.equal(html.match(/Exit without saving/g).length,1);
for(const id of ['bulk']){
    assert(html.includes('id='+id+' type=number min=128 max=1012 step=4'));
}
const file=fs.readFileSync(process.argv[2]);
async function run(cancel,damage,exit=false){
    const bytes=Uint8Array.from(file);
    if(damage)bytes[0]^=1;
    const fields={};
    for(const m of html.matchAll(/ id=(\w+)/g))fields[m[1]]={value:'',validity:{valid:true},setAttribute(){},add(){},replaceChildren(){}};
    fields.file.files=[{size:bytes.length,arrayBuffer:()=>bytes.buffer}];
    const location={hash:''};
    let saved,exited;
    const sectors=[];
    let step=0;
    const fetch=async(path,req)=>{
        if(path=='/'){
            const params=Object.fromEntries(new URLSearchParams(req.body));
            if(params.action.startsWith('src')){
                assert.equal(params.token,token);
                const reply={srccheck:'GitHub generation 2. Running build 1. Firmware 2. Outtrigger 1.',
                    srclocal:'Local firmware ready 123456789abc',srcpaired:'Starting paired update.',
                    srcpatch:'GitHub generation 2. Firmware 2. Outtrigger 1 installed.',
                    srcloader:'Loader available v2, 123529 bytes.',srcload:'Loader installed. Restart the Pico.',
                    srcsdloader:'Installing signed SD loader. Watch the OLED.',
                    srcinstall:'Starting firmware',srcreset:'Resetting Pico settings.'};
                assert(params.action in reply);
                return {text:()=>reply[params.action]};
            }
            if(params.action=='exit'){exited=params;return {text:()=> 'Setup closed. No settings were saved.'};}
            if(params.action=='save'){saved=params;return {text:()=> 'Checking settings.'};}
            const state={sources:[["GitHub","https://example.org/","",1,0,1]],card:1,...(damage?{}:{bulk:768,bulkmax:896,bulkapp:0}),host:'192.0.2.42',interface:'Wi-Fi',slot:0,capable:1,installed:0,
                token:params.pin==='0123'?token:'',profiles:[{ssid:'486f6d65',used:1,lan:0,dns:'192.0.2.1'}]};
            return {text:()=>JSON.stringify(state)};
        }
        assert.equal(path,'/stock');
        assert.equal(req.headers['Content-Type'],'application/octet-stream');
        const body=Buffer.from(req.body);
        assert.equal(body.subarray(0,32).toString(),token);
        assert.equal(body.readUInt16BE(32),step);
        if(step<168)sectors.push(body.subarray(34));
        else assert.deepEqual(body.subarray(34),sectors[(step+1)%168]);
        const status=step===167?'VERIFIED':step===335?'DONE':'NEXT';
        step++;
        return {text:()=>status};
    };
    const window={};
    vm.runInNewContext(script+'\n'+strings(fs.readFileSync(__dirname+'/../firmware/setup_trust.h','ascii'))+'\n'+extra,{document:{getElementById:k=>fields[k]||(['p0','e0','a0','t0','p1','e1'].includes(k)?fields[k]={}:null)},window,location,Option:class{},
        URLSearchParams,TextDecoder,TextEncoder,fetch,confirm:()=>!cancel});
    await new Promise(setImmediate);
    assert(fields.editor.disabled && fields.save.disabled && fields.exit.disabled);
    assert.equal(fields.ssid.value,'Home');
    fields.pin.value='0123';fields.login.onsubmit({preventDefault(){}});
    await new Promise(setImmediate);
    assert(!fields.editor.disabled && !fields.save.disabled);
    assert.equal(fields.bulk.value,damage?1012:768);
    fields.bulk.value='256';
    assert(fields.dcname.disabled && fields.dcemail.disabled);
    fields.dcnow.checked=true;fields.dcnow.oninput();
    assert(!fields.dcname.disabled && !fields.dcemail.disabled);
    assert(fields.logkb.disabled);
    fields.sdlog.checked=true;fields.sdlog.oninput();
    assert(!fields.logkb.disabled);
    fields.a0.onchange({target:{checked:true}});
    assert(!ui.includes("Arm dcload"));
    fields.bba.value='1';fields.dns.value='192.0.2.3';fields.advanced.onclick();window.onhashchange();
    assert.equal(fields.gamespy.checked,true);fields.gamespy.checked=false;
    fields.debug.checked=true;fields.debughost.value='192.0.2.21';
    fields.dual.checked=true;fields.dual.onchange();
    assert(!fields.upload.hidden);
    if(exit){
        assert(!fields.exit.disabled);
        fields.editor.oninput();
        await fields.exit.onclick();
        assert.equal(saved,undefined);
        if(cancel){
            assert.equal(exited,undefined);
            assert(!fields.exit.disabled && !fields.save.disabled);
            assert.equal(fields.dns.value,'192.0.2.3');
        }else{
            assert.deepEqual(exited,{action:'exit',token});
            assert.match(fields.setup.textContent,/Setup closed/);
            assert(fields.save.disabled && fields.exit.disabled);
        }
        return;
    }

    await fields.go.onclick();
    if(!cancel){fields.normal.onclick();window.onhashchange();}
    fields.dcnow.checked=true;fields.dcname.value='Test';fields.dcemail.value='test@example.org';
    await fields.save.onclick();
    assert.equal(saved.bulk,'256');assert.equal(saved.prefs,'16384|1;3|@||;1|@sd||;');
    assert.equal(saved.dcnow,'1');assert.equal(saved.dcname,'Test');assert.equal(saved.dcemail,'test@example.org');
    assert.equal(saved.gamespy,'0');assert.equal(saved.bba,'1');assert.equal(saved.token,token);assert.equal(saved.dns,'192.0.2.3');
    assert.equal(saved.debughost,'192.0.2.21');assert.equal(saved.debug,'1');
    assert.equal(step,damage?0:cancel?168:336);
    if(!damage)assert.equal(crypto.createHash('sha256').update(Buffer.concat(sectors)).digest('hex'),
        'c60ec5937ec16a1c56b86446a01d4eca4b10f66cb4ffd28ca343823b9b0bfcf6');
    assert.match(fields.msg.textContent,damage?/Invalid/:cancel?/Cancelled/:/Installed/);
}
(async()=>{await run(false,true);await run(true,false);await run(false,false);
    await run(true,false,true);await run(false,false,true);
    console.log("Browser updater script passed");})();
