"""Print an object's code: ev.py <project> <object> [event-prefix]"""
import sys,xml.etree.ElementTree as ET
E={0:'create',1:'destroy',2:'alarm',3:'step',4:'collision',5:'keyboard',6:'mouse',7:'other',8:'draw',9:'keypress',10:'keyrelease'}
r=ET.parse(sys.argv[1]+'/objects/'+sys.argv[2]+'.object.gmx').getroot();print('=====',sys.argv[2],'parent',r.findtext('parentName'))
for e in r.iter('event'):
    k=E[int(e.get('eventtype'))]+'.'+str(e.get('enumb') or e.get('ename'))
    if len(sys.argv)<4 or k.startswith(sys.argv[3]):
        print('---',k)
        for a in e.iter('argument'):print(a.findtext('string'))
