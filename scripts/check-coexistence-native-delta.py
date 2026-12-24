#!/usr/bin/env python3
"""Isolate exact coexistence observation/admission hooks from the native code."""
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1]
tag = 'ac9560-awdl-beta-1-r26'
for name in ['phy.cpp', 'hw.cpp', 'mac80211.cpp', 'ItlIwm.cpp', 'rx.cpp', 'tx.cpp', 'power.cpp']:
    path = 'itlwm/hal_iwm/' + name
    baseline = subprocess.check_output(['git', 'show', tag + ':' + path], cwd=root, text=True)
    candidate = (root / path).read_text()
    if name=='tx.cpp':
        start=candidate.rindex('#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)',0,candidate.index('    const bool listenerOwner='))
        end=candidate.index('\n    XYLog',start)
        assert candidate[start:end]=='#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)\n    const bool listenerOwner=awdlListenerQueueOwner(sta_id,qid,fifo,ssn,tid,agg);\n    ItlP2p::ListenerStationLease::QueueWriter listenerLane(awdlListenerStation,qid==2 || sta_id==2,listenerOwner);\n    if(!listenerLane)return EBUSY;\n    const bool firmwareQueue=listenerOwner && (awdlListenerContextTrace.action==11 || awdlListenerContextTrace.action==12 || awdlListenerContextTrace.action==13 || awdlListenerContextTrace.action==14) &&\n        awdlListenerContextTrace.state.ticket.role==6 &&\n        isset(sc->sc_enabled_capa,IWM_UCODE_TLV_CAPA_DQA_SUPPORT);\n#else\n    const bool firmwareQueue=false;\n#endif\n'
        candidate=candidate[:start]+'#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)\n    ItlP2p::ListenerStationLease::QueueWriter listenerLane(awdlListenerStation,qid==2 || sta_id==2,\n        awdlListenerQueueOwner(sta_id,qid,fifo,ssn,tid,agg));\n    if(!listenerLane)return EBUSY;\n#endif\n'+candidate[end:]
        start=candidate.index('    // DQA firmware owns SCD configuration')
        end=candidate.index('    err = iwm_send_cmd_pdu',start)
        block=candidate[start:end]
        assert block.startswith('    // DQA firmware owns SCD configuration for the authorized P2P lane (Linux cfg=NULL).\n    if(!firmwareQueue) {\n')
        body=block.split('    if(!firmwareQueue) {\n',1)[1].rsplit('    }\n\n',1)[0]
        candidate=candidate[:start]+''.join(line[4:] if line.strip() else line for line in body.splitlines(True))+candidate[end:]
    candidate=candidate.replace('#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)\n        if(code==IWM_BT_PROFILE_NOTIFICATION)awdlSharedBtObservation(pkt->data,iwm_rx_packet_payload_len(pkt));\n#endif\n','')
    candidate=candidate.replace('#ifdef AIRPORT_VTD\n                awdlSharedTimeEventNotify(pkt->data, iwm_rx_packet_payload_len(pkt));\n#endif\n','')
    candidate=candidate.replace('''#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)
    // The LISTENER owns device PS until teardown; restore recomputes current policy.
    if (getMainWorkLoop()->inGate() && awdlListenerContextTrace.power.deferPolicy()) return 0;
#endif
''','')
    candidate=candidate.replace('qid==2 || sta_id==2,\n        awdlListenerQueueOwner(sta_id,qid,fifo,ssn,tid,agg)', 'qid==2 || sta_id==2')
    for condition in ['qid==2','qid==2 || sta_id==2']:
        candidate=candidate.replace('''
#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)
    ItlP2p::ListenerStationLease::QueueWriter listenerLane(awdlListenerStation,'''+condition+''');
    if(!listenerLane)return EBUSY;
#endif
''','')
    candidate=candidate.replace('#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)\n    ItlP2p::ListenerStationLease::QueueWriter listenerTxLane(awdlListenerStation,qid==2);\n    if(!listenerTxLane){mbuf_freem(m);return EBUSY;}\n#endif\n','')
    candidate = candidate.replace('''#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)
    if(awdlListenerRxWire(pktdata,diagnosticWireLength)){mbuf_freem(m);return;}
#endif\n''', '')
    candidate = candidate.replace('#include "../awdl/CoexistenceObservationRuntime.hpp"\n', '')
    candidate = candidate.replace('#include "../awdl/CoexistenceImageRuntime.hpp"\n', '')
    candidate = candidate.replace('#include "../awdl/SharedMacRuntime.hpp"\n', '')
    candidate = candidate.replace('#include "../awdl/ListenerContextRuntime.hpp"\n', '')
    candidate = candidate.replace('#include "../awdl/SharedNativeRuntime.hpp"\n', '')
    candidate=candidate.replace('#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)\n    if(awdlSharedManagementResponse(pkt))return;\n#endif\n','')
    candidate=candidate.replace('#ifdef AIRPORT_WCL\n            that->awdlSharedManagementStopped();\n#endif\n','')
    candidate = candidate.replace('    if(!awdlSharedCommandAllowed(hcmd)) {hcmd->resp_pkt=nullptr;return EBUSY;}\n', '')
    candidate = candidate.replace('#ifdef AIRPORT_WCL\n    awdlSharedHardwareStopped();\n#endif\n', '')
    candidate = candidate.replace('''#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)
    const uint32_t imageGeneration=uint32_t(sc->sc_generation);
    ItlP2p::CoexistenceObserver::ImageStamp imageStamp;
#endif
''', '')
    for call in ['imageStamp=awdlCoexistImageStopped(imageGeneration);', 'awdlCoexistImageReady(imageStamp);']:
        candidate = candidate.replace('#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)\n    ' + call + '\n#endif\n', '')
    candidate = re.sub(r'#if defined\(AIRPORT_WCL\) && defined\(AIRPORT_VTD\)\n'
                       r'    (?:coexistenceToken=awdlCoexistResourceBegin\(hcmd(?:,ring->qid,idx)?\);|'
                       r'awdlCoexistResourceFinish\(coexistenceToken,hcmd,err\);|'
                       r'awdlCoexistResourceInvalidate\(\);)\n#endif\n', '', candidate)
    candidate = candidate.replace('''#if defined(AIRPORT_WCL) && defined(AIRPORT_VTD)
            awdlCoexistResourceAck(pkt,len);
#endif
''', '')
    candidate = re.sub(r'#ifdef AIRPORT_WCL\n(?:'
                       r'    ItlP2p::CoexistenceObserver::Token coexistenceToken;|'
                       r'    awdlCoexistResourceInvalidate\(\);|'
                       r'            that->awdlCoexistResourceInvalidate\(\);)\n#endif\n', '', candidate)
    candidate = candidate.replace('''        if (epoch != dmaEpoch || generation != sc->sc_generation) {
#ifdef AIRPORT_WCL
            awdlCoexistResourceFinish(coexistenceToken,hcmd,ENXIO);
#endif
            return ENXIO;
        }''', '''        if (epoch != dmaEpoch || generation != sc->sc_generation)
            return ENXIO;''')
    assert candidate == baseline, path + ': unexpected change beyond observation hooks'
    print('PASS native source outside explicit coexistence hooks:', path)
