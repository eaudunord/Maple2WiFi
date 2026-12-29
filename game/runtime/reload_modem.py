"""Fail closed on unfamiliar combinations of DTE, Maple and probe code."""
import struct
from zlib import crc32
from library_plans import runtime as rt, users


def slot_literals(b):
    """Inventory PC-relative users, using P1/P2 aliases of the G2 modem aperture."""
    return {i-2 for hi in (0x80,0xa0) for i in rt.allof(b,bytes((0x60,hi)))
            if i%4==2 and (rt.word(b,i-2)&0xffff) < 0x1000 and users(b,i-2)}


def reset_pair(b, model):
    return (model>=222 and model+8<=len(b) and
            rt.word(b,model)==0xa0600004 and rt.word(b,model+4)==0xa0600480 and
            users(b,model)==[222] and users(b,model+4)==[216] and
            crc32(b[model-222:model-150])==0x46638168 and
            crc32(b[model-220:model-184])==0xf07e230a)


def launcher_probes(b):
    """Recognize the two-call ID reader with or without an embedded loader."""
    refs=slot_literals(b)
    if any(i%4==0 and i not in refs for i in rt.ptr(b,0xa0600480)):
        return {}
    ids=[i for i in refs if rt.word(b,i)==0xa0600000]
    if len(ids)!=1:
        return {}
    probe=ids[0]-4
    if (probe<452 or rt.word(b,probe-4)!=0xa0600004 or
            users(b,probe-4)!=[426] or users(b,probe)!=[424,400] or
            users(b,probe+4)!=[400] or
            crc32(b[probe-432:probe-278]) not in (0xeadabc46,0x0ceb2d49)):
        return {}
    helper=rt.word(b,probe)-rt.base
    if (helper<0 or helper+52>len(b) or helper%2 or
            crc32(b[helper:helper+52])!=0xf01d1f32):
        return {}
    sites={probe:"modem_id"}
    remaining=refs-{probe-4,probe+4}
    if remaining:
        model=min(remaining)
        if remaining!={model,model+4} or not reset_pair(b,model):
            return {}
        sites.update({model:"model_byte",model+4:"reset_latch"})
    return sites


def modem_sites(b, fix, events=False):
    try:
        net, sites = recognize(b, events)
    except (ValueError, IndexError, struct.error):
        return None
    rt.need(not set(sites).intersection(fix), "Modem and loader share a site")
    start = net["workspace"] - (rt.base if rt.word(b,44)&0x80000000 else 0x0c010000)
    rt.need(not any(start-3 <= off < start+1024 for off in (*sites,*fix)),
            "Modem buffer conflict")
    fix.update(sites)
    return net


def recognize(b, events):
    base = rt.base if rt.word(b,44)&0x80000000 else 0x0c010000
    word = lambda i: rt.word(b, i)
    def matches(i, n, digest):
        return 0 <= i <= len(b)-n and crc32(b[i:i+n]) == digest
    def refs(value):
        return {i: users(b, i) for i in rt.ptr(b, value) if not i % 4}
    # This older VOOT provider uses the same five-entry callback ABI and
    # a different physical modem ring block. Its 1024-byte RX area is idle
    # once all three DTE methods have been redirected.
    if crc32(b)==0xbb79f8ce:
        import hashlib
        rt.need(hashlib.sha256(b).hexdigest()==
                "a56c601e5316e87f7a0a5cbeb175e87e446d80646629a6ef6919828c6b80cf2e"
                and events and not any(b[0x15b08c:0x15b48c])
                and rt.eol_site(b,base,0x5d31c)==0x5bbb0
                and word(0x691b8)==0x8c07fd00, "Virtual On callback layout")
        return dict(timer=word(0x691b8), context=word(0x5d31c+80),
                    workspace=0x8c16b08c, kind="events", components=["VOOT"]), {
            0x69058:"opened",0x6905c:"dte_close",0x69060:"dte_event",
            0x5bbb0:"final",0x6fae0:"reset_latch",0x6fcac:"modem_identity"}
    _, _, _, _, table, m, timer, country, probe, _, _ = rt.detect(b,base,extended=True)
    start, tick = word(table)-base, word(timer)-base
    if base!=rt.base:
        rt.need((probe or (events and crc32(b)==0xc8e878a0)) and timer==start+418 and table==start+114, "Unsupported P0 layout")
    rt.need(rt.context_ok(b,base,m), "Context outside RAM")
    rt.need(6856 <= m <= len(b)-84 and not word(m+80)%4 and
            not tick%2 and matches(tick,32,0x33036e9e), "Maple context or timer")
    ids, models, aux, reset = map(refs, (0xa0600000,0xa0600004,0xa0600008,0xa0600480))
    # Match optional library components independently. Every literal in these
    # four families must be accounted for, including the guarded fallbacks.
    def take(pool, distances):
        i = rt.one((i for i,u in pool.items() if u==distances), "slot literal")
        del pool[i]
        return i

    z = take(reset,[122])
    rt.need(matches(z-134,30,0x4aa0a00e), "Reset routine")
    extra = {}
    parts = []
    # Sega multi-transport releases include an independent register-level
    # provider (2) alongside SCIF (0) and the DTE vtable (1). Route both
    # the dispatch comparison and its saved provider index to DTE.
    multi = {
        0xdf5b81bf: ("3e025a89f69ff399279ab6d64c606962b47794268a747b58dd5394174873b4a7",0x149040),
        0x8d1dfad2: ("2b12e9191a51bdeba7b1d6fd7da0399ba28cdbca479bc42af2cd7375caeca756",0x1a8820),
        0x614173e6: ("d3d56fe45fc61358254fe52eb6fde4f6e9418aa77597149c60321a1f986c7267",0xc360c),
    }.get(crc32(b))
    if multi:
        import hashlib
        digest,dispatch=multi
        rt.need(events and hashlib.sha256(b).hexdigest()==digest and
                b[dispatch:dispatch+12]==bytes.fromhex("e62f4360224f0188068d436e"),
                "Multi-transport selector")
        extra[dispatch]=0xe0012fe6
        extra[dispatch+8]=0xee018d06
        extra[take(reset,[94,66])]="reset_latch"
        extra[take(reset,[66,38])]="reset_latch"
        extra[take(models,[192])]="model_byte"
        parts.append("multi")
    if aux:
        first = take(ids,[90])
        second = take(ids,[166])
        latch = take(reset,[202])
        caller = latch+24
        rt.need(models.pop(first+4,None)==[86] and aux.pop(first+8,None)==[80]
                and matches(first-90,40,0x21f5c1d5)
                and models.pop(second+4,None)==[160] and aux.pop(second+12,None)==[152]
                and matches(second-184,184,0xb2f75dbd) and word(second+8)==0xffff0001
                and matches(latch-202,72,0x0d5603d6)
                and matches(caller-206,42,0xe93c6f54) and users(b,caller)==[190]
                and rt.ptr(b,base+second-184)==[caller], "Alternate adapter calls")
        # The first test branches before the model and scratch accesses on
        # nonzero country. The second returns the same result at its caller.
        extra.update({first:"modem_identity",latch:"reset_latch",caller:"other_probe"})
        parts.append("alternate")
    if [222] in models.values():
        model = take(models,[222])
        rt.need(reset.pop(model+4,None)==[216] and matches(model-222,72,0x46638168)
                and matches(model-220,36,0xf07e230a), "Model check")
        extra.update({model:"model_byte",model+4:"reset_latch"})
        parts.append("model")
    if [276,224] in reset.values():
        import hashlib
        rt.need(events and hashlib.sha256(b).hexdigest()==
                "1da71e196befcbe9e50e8b37e284cd648b91ff367c780594c0b9e39b9c03f0f9"
                and word(0x8671c)==0xa1068901 and word(0xd462c)==0x8c097510,
                "Unexpected Planetweb reset state")
        # Racer's Planetweb requires a command echo and two informational
        # modem ID exchanges. The adapter returns bare OK to AT&F.
        extra.update({0x8671c:0x00098901,0xd462c:"planet_reset"})
        p = take(reset,[276,224])
        rt.need(timer==start+542 and matches(p-276,80,0x76bd9b76) and
                crc32(b)==0x82f608af, "Unrecognized browser reset")
        extra[p]="reset_latch"
        parts.append("browser reset")
    pulse = [168,116] in reset.values()
    if pulse:
        # The two users write zero then one. Keep the stock wait between them.
        p = take(reset,[168,116])
        rt.need(timer==start+542 and matches(p-168,80,0x4c4ae4e8), "Unknown reset pulse")
        extra[p]="reset_latch"
        parts.append("pulse")
    rt.need(not reset and not aux, "Unrecognized reset or auxiliary port")
    # Inventory the original DSP base users too. These stay stock and should
    # be unreachable through the redirected entry points. This checks literal
    # shapes only. Derived addresses and runtime reachability need tracing.
    dsp = []
    for i in rt.allof(b,b"\x60\xa0"):
        if i%4!=2:
            continue
        addr = word(i-2)
        if not 0xa0600000<=addr<0xa0601000 or addr in (0xa0600000,0xa0600004,0xa0600008,0xa0600480):
            continue
        dist = users(b,i-2)
        if not dist:
            continue
        if multi and i<start:
            continue
        rt.need(addr==0xa0600400, "Additional modem register")
        dsp.append((tuple(dist),crc32(b[i-2-dist[0]:i+10-dist[0]])))
    prelude = []
    if "alternate" in parts:
        prelude = [((228,),0xa04ba0c3),
                   ((128,),0xf871825b) if probe or crc32(b)==0x93b6ec60 else ((140,),0xf463c71f),
                   ((158,),0x90388279), ((106,66),0x6a26fab5), ((66,),0xcb30f296)]
    expected = {(74,):((160,),0x0bb79afd), (114,102):((98,),0x6d0a3388), (204,192):((156,),0x9012d692),
                (100,88):((164,),0x7923058c) if timer==start+542 else ((170,),0x95189b13)}
    rt.need(dsp==prelude+[expected.get(tuple(users(b,country)))], "Unexpected DSP base users")
    sites = {table:"opened",table+4:"dte_close",table+8:"dte_event",
             rt.eol_site(b,base,m):"final",country:"modem_identity",z:"reset_latch"}
    event = word(table+8)-base
    rt.need(any(matches(event,54,c) for c in (0x0eccb712,0xb8a368a1,0x82a78109)),
            "Unverified line configuration getter")
    workspace = rt.modem_workspace(b,base)
    net = dict(timer=word(timer), context=word(m+80), workspace=workspace)
    net["components"] = parts
    if table == start+142:
        rt.need(timer == start+510 and matches(start,110,0xc8d627c7)
                and matches(start+384,46,0x6a1a2f10) and not probe and not models
                and ((ids == {country:[204,192]} and matches(country-204,24,0x62cdfbb7)) or
                     (ids == {country:[74]} and matches(country-74,6,0x747cd710) and crc32(b)==0x940fd0a6)),
                "DreamKey layout")
        at, rings, status = rt.dreamkey(b)
        net.update(kind="dreamkey", dk=dict(RINGS=base+rings, STATUS=status,
                                            TX=word(rings), RX=word(rings+12)))
        sites[table+8] = "dk_event"
        sites.update({at:0x412bd101,at+4:0x00090009,at+8:"dk_return"})
        rt.need(len(sites)==9, "DreamKey overlap")
    else:
        rt.need(table == start+114 and matches(start,110,0x339ea7df), "DTE open")
        if timer == start+418:
            rt.need(matches(start+330,46,0x2ed4ab79) and matches(start+302,8,0x400d229f)
                    and matches(start+356,6,0x2832e48e), "DTE close")
            if (base!=rt.base or multi) and probe:
                rt.need(probe>=436 and models=={probe-4:[430]} and ids.pop(probe+4,None)==[404]
                        and users(b,probe)==[428,404] and matches(probe-436,154,0xcb70b1e9)
                        and word(probe)%2==0 and matches(word(probe)-base,52,0xf01d1f32),
                        "Unexpected P0 ID reader")
                sites[probe]="modem_id"
                parts.append("P0 helper")
            elif probe:
                parts.append("helper")
                rt.need(probe>=432 and models=={probe-4:[426]} and ids.pop(probe+4,None)==[400]
                    and users(b,probe)==[424,400] and
                    (matches(probe-432,154,0xeadabc46) or matches(probe-432,154,0x0ceb2d49))
                    and word(probe)%2==0 and matches(word(probe)-base,52,0xf01d1f32),
                    "Unexpected ID reader")
                sites[probe]="modem_id"
            else:
                rt.need(not models and events, "Direct DTE requires event callbacks")
        else:
            rt.need((events or pulse) and timer==start+542 and not probe and not models
                    and matches(start+330,46,0x3b7b5ee4) and matches(start+302,8,0x7f4e9f43)
                    and matches(start+356,6,0xe4c2321d), "Direct DTE layout")
        rt.need((ids=={country:[114,102]} and matches(country-114,24,0x053ff8c7)) or
                (ids=={country:[100,88]} and matches(country-100,24,0x69332b19)), "Country reader")
        net.update(kind="events" if events else "plain")
        rt.need(len(sites)==6+bool(probe), "Overlapping sites")
    rt.need(not set(extra).intersection(sites), "Shared probe literal")
    sites.update(extra)
    rt.need(all(rt.word(b,i)>>16==0xa060 for i in slot_literals(b)),
            "Unrecognized modem alias")
    return net,sites


def render_modem(rows):
    dk = [r["network"]["dk"] for r in rows if (r["network"] or {}).get("dk")]
    out = []
    if any(s["value"]=="planet_reset" for r in rows for s in r.get("sites",())):
        out.append("#define PLANET_RESET")
    if dk:
        rt.need(all(d==dk[0] for d in dk), "Conflicting DreamKey contexts")
        out.append("#define RELOAD_DK")
        out.extend(f"#define DK_{k} {v:#x}" for k,v in dk[0].items())
    out.append("static const struct Binding {U context,timer,kind,workspace;} bindings[]={")
    for r in rows:
        n = r["network"]
        if n:
            kind = {"plain":1, "events":2, "dreamkey":3}[n["kind"]]
            out.append("{%#x,%#x,%d,%#x}," % (n["context"],n["timer"],kind,n["workspace"]))
        else:
            out.append("{0,0,0,0},")
    return "\n".join(out+["};"])
