import json,re,pathlib
root=pathlib.Path(__file__).resolve().parents[1]
schema=json.loads((root/'settings-schema.json').read_text())['settings']
code=(root/'include/settings_backend.h').read_text()
rows=re.findall(r'\{"([^"\n]+)",(\d+),(\d+),(true|false),(true|false),Policy::(\w+)\}',code)
assert len(rows)==len(schema)==41
policy={'Live':'live','ConfirmReboot':'local_confirmation_reboot','ActionOnly':'action_only'}
for (key,lo,hi,boolean,persistent,pol),row in zip(rows,schema):
 assert (key,int(lo),int(hi),boolean=='true',persistent=='true',policy[pol])==(row['key'],row['min'],row['max'],row['kind']=='boolean',row['storage']=='nvs',row['policy']),row
print('PASS: schema descriptors match all 41 C++ entries')
