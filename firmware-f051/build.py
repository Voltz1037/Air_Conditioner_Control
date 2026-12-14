import argparse
import os, re, subprocess, concurrent.futures
from pathlib import Path

parser = argparse.ArgumentParser(description='Build the STM32F051 remote firmware.')
parser.add_argument('--generate-only', action='store_true',
                    help='Generate protocol C++ sources for the Keil project.')
args = parser.parse_args()
os.chdir(Path(__file__).resolve().parent)
lib=Path(os.getenv('IRREMOTE_SRC','../deps/irremote/src')).resolve()
out=Path('build'); out.mkdir(exist_ok=True)
tools=Path(os.getenv('ARMCLANG_BIN',r'E:\STM\KEIL 5.27\ARM\ARMCLANG\bin'))
cmsis=Path('../deps')
protocols='HAIER_AC HAIER_AC_YRW02 HAIER_AC160 HAIER_AC176 GREE MIDEA COOLIX TCL112AC KELVINATOR DAIKIN DAIKIN152 PANASONIC_AC ELECTRA_AC KELON KELON168 TCL96AC TEKNOPOINT COOLIX48'.split()
def src(name): return (lib/(name+'.cpp')).read_text(encoding='utf-8')
def methods(source,regex):
    found=[]
    for match in re.finditer(r'^(?:'+regex+r')\b[^;{}]*\{',source,re.M):
        depth=1
        for token in re.finditer(r'//[^\n]*|/\*[\s\S]*?\*/|[{}]',source[match.end():]):
            if token[0]=='{': depth+=1
            if token[0]=='}': depth-=1
            if not depth:
                found.append(source[match.start():match.end()+token.end()]);break
    return found
def emit(name,data):
    target = out / (name + '.cpp')
    if not target.exists() or target.read_text(encoding='utf-8') != data:
        target.write_text(data, encoding='utf-8')
    return target
files=[]
brands='Haier Gree Midea Coolix Tcl Kelvinator Daikin Panasonic Electra Kelon'.split()
headers=''.join('#include "ir_'+b+'.h"\n' for b in brands)
for b in brands:
    s=src('ir_'+b).replace('repeat - (getSwingVStep() && repeat > 0) ? 1 : 0','repeat - ((getSwingVStep() && repeat > 0) ? 1 : 0)')
    s=re.sub(r'^String [^;{}]*::toString\([^{}]*\{.*?^\}', '',s,flags=re.M|re.S)
    files.append(emit(b,s))
ac=methods(src('IRac'),r'void IRac::(?:haier|haierYrwo2|haier160|haier176|gree|coolix|tcl112|midea|kelvinator|daikin|daikin152|panasonic|electra|kelon)')
def prepare_ac(function):
    name=re.search(r'IRac::(\w+)',function)[1]
    hooks={'haier':'ac->setCommand(haier_command);','haierYrwo2':'ac->setButton(haier_button);','haier160':'ac->setButton(haier_button);','haier176':'ac->setButton(haier_button);','gree':'ac->setTimer(native_minutes);','tcl112':'ac->setOnTimer(native_on?native_minutes:0); ac->setOffTimer(native_on?0:native_minutes);'}
    return function.replace('ac->send();',hooks.get(name,'')+'\n  ac->send();')
ac=[prepare_ac(f) for f in ac]
files.append(emit('teknopoint',src('ir_Teknopoint')))
files.append(emit('encoders',headers+'static unsigned haier_command,haier_button,native_minutes,native_on;\n'+'\n'.join(ac).replace('void IRac::','static void ')+ '\n' +Path('dispatch.inc').read_text()))
base,ns=src('IRutils').split('namespace irutils {',1)
pattern=r'(?:void|uint\d+_t|bool|float) (?:reverseBits|sumBytes|sumNibbles|xorBytes|invertBits|countBits|celsiusToFahrenheit|fahrenheitToCelsius|getBit|setBit|setBits|uint8ToBcd|bcdToUint8)'
files.append(emit('utils','#include "IRutils.h"\n#include <algorithm>\n'+'\n'.join(methods(base,pattern))+'\nnamespace irutils {\n'+'\n'.join(methods(ns,pattern))+'\n}'))
files.append(emit('carrier','#include "IRsend.h"\n#include "IRtimer.h"\n#include <algorithm>\n'+Path('carrier.inc').read_text()+'\n'.join(methods(src('IRsend'),r'void IRsend::(?:sendGeneric|sendData)'))))
files+=list(Path('.').glob('*.c'))
rx=methods(src('IRrecv'),r'(?:bool|uint8_t|uint16_t|uint32_t|match_result_t) IRrecv::(?:_validTolerance|ticksLow|ticksHigh|match|matchAtLeast|matchMark|matchSpace|matchMarkRange|matchSpaceRange|matchData|matchBytes|_matchGeneric|matchGeneric)')
receiver='#include "Arduino.h"\n#define private public\n#include "IRrecv.h"\n#undef private\n#include "IRutils.h"\n#include <algorithm>\n#define DPRINT(x)\n#define DPRINTLN(x)\n'
receiver+='IRrecv::IRrecv(uint16_t,uint16_t,uint8_t,bool):irparams_save(nullptr),_tolerance(25){}\nIRrecv::~IRrecv(){}\n'
files.append(emit('receiver',receiver+'\n'.join(rx).replace('MS_TO_USEC(params.timeout)','125000UL')+'\n'+Path('identify.inc').read_text()))
mits=src('ir_Mitsubishi')
files.append(emit('tcl_decode',mits[:mits.index('// Constants')]+ '\n'.join(re.findall(r'^const uint[^;{]+;',mits,re.M))+'\n'+ '\n'.join(methods(mits,r'bool IRrecv::decodeMitsubishi112'))))
if args.generate_only:
    print('IR protocol sources ready')
    raise SystemExit(0)

flags=['-DDECODE_MITSUBISHI112=1','--target=arm-arm-none-eabi','-mcpu=cortex-m0','-mthumb','-Oz','-ffunction-sections','-fdata-sections','-I.','-I'+str(lib),'-I'+str(cmsis/'cmsis-device/Include'),'-I'+str(cmsis/'cmsis-core/CMSIS/Core/Include'),'-D_IR_ENABLE_DEFAULT_=false']+['-DSEND_'+i+'=1' for i in protocols]+['-DDECODE_'+i+'=1' for i in protocols if i!='COOLIX48']
def compile(f):
    obj=out/(f.stem+'.o')
    extra=['-include','Arduino.h','-std=c++11','-fno-exceptions','-fno-rtti'] if f.suffix=='.cpp' else ['-std=gnu11']
    subprocess.run([tools/'armclang.exe',*flags,*extra,'-c',f,'-o',obj],check=True)
    return obj
with concurrent.futures.ThreadPoolExecutor(6) as pool: objs=list(pool.map(compile,files))
subprocess.run([tools/'armlink.exe','--scatter','app.sct','--entry=Reset_Handler','--map','--list=build/remote.map','-o',out/'remote.axf',*objs],check=True)
subprocess.run([tools/'fromelf.exe','--bin','--output=build/remote.bin','build/remote.axf'],check=True)
print('Image bytes', (out/'remote.bin').stat().st_size)
