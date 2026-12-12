# Generates fakes for every abstract interface in Platform.h / DisplayDriver.h:
# each pure virtual returns a zero value, so the base firmware UI can run on a PC.
import re, sys
src = open(sys.argv[1]).read() + "\n" + open(sys.argv[2]).read()
src = re.sub(r"//[^\n]*", "", src)  # comments inside signatures
out = ['#pragma once', '#include "Platform.h"', '#include "DisplayDriver.h"', '#include <string.h>', '#include <tuple>']
for m in re.finditer(r'class (\w+)(?:\s*:\s*public (\w+))?\s*\{(.*?)\n\};', src, re.S):
    name, body = m.group(1), m.group(3)
    pv = re.findall(r'virtual\s+([^;{]*?)\s*=\s*0;', body, re.S)
    if not pv:
        continue
    out.append(f'struct Fake{name} : {name}\n{{')
    for sig in pv:
        sig = ' '.join(sig.split())
        sig = re.sub(r'\s*=\s*[^,)]+(?=[,)])', '', sig)  # drop default args
        ret = sig.split('(')[0].rsplit(' ', 1)[0].strip()
        if sig.startswith('void (*getStartDisplayFunc'):
            continue
        body = '{}' if ret == 'void' else ('{ return {}; }' if 'tuple' in ret else '{ return 0; }')
        out.append(f'    {sig} override {body}')
    out.append('};')
print('\n'.join(out))
