"""Run the real controller against GPIO, scheduler and reader fakes on the host.

Hardware noise/airflow still needs physical verification; these tests verify
that power state and restored settings cannot cause stale readings or a late
warmup callback to re-enable an explicitly disabled module.
"""
from pathlib import Path
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]

def write_fakes(tmp_path):
    def put(path, text):
        p = tmp_path / path; p.parent.mkdir(parents=True, exist_ok=True); p.write_text(text)
    put("esphome/core/component.h", r'''
#pragma once
#include <functional>
#include <map>
#include <string>
#include <cstdint>
namespace esphome {
namespace setup_priority { constexpr float DATA=600; }
class Component { public:
 virtual ~Component()=default; virtual void setup(){}; virtual void dump_config(){};
 virtual float get_setup_priority()const{return 600;}
 std::map<std::string,std::pair<uint32_t,std::function<void()>>> timers;
 void set_timeout(const char*n, uint32_t ms, std::function<void()> f){timers[n]={ms,f};}
 bool cancel_timeout(const char*n){return timers.erase(n)>0;}
 bool has(const char*n){return timers.count(n)>0;}
 uint32_t delay_of(const char*n){return timers.at(n).first;}
 void fire(const char*n){auto it=timers.find(n);if(it==timers.end())return;auto f=it->second.second;timers.erase(it);if(f)f();}
 void status_set_warning(){} void status_clear_warning(){}
}; }
''')
    put("esphome/core/hal.h", r'''
#pragma once
namespace esphome { class GPIOPin {public: bool value=true;int writes=0;void setup(){};
 void digital_write(bool v){value=v;writes++;}}; }
''')
    put("esphome/core/log.h", '#pragma once\n#define ESP_LOGCONFIG(...)\n#define ESP_LOGI(...)\n#define ESP_LOGW(...)\n#define LOG_PIN(...)\n')
    put("esphome/components/pmsa003i/pmsa003i.h", r'''
#pragma once
#include <cmath>
namespace esphome {
namespace sensor {class Sensor {public:float state=0; void publish_state(float x){state=x;}};}
namespace pmsa003i {class PMSA003IComponent {public:
 bool failed=false,running=true;int updates=0;float pm=0;sensor::Sensor *out=nullptr;
 void stop_poller(){running=false;} void start_poller(){running=true;}
 void update(){updates++; if(out) out->publish_state(pm);} bool is_failed(){return failed;} void status_clear_warning(){}
};} }
''')


def test_pm_power_and_recovery(tmp_path):
    write_fakes(tmp_path)
    source = tmp_path / "test.cpp"
    source.write_text(r'''
#include "cgdn1_pm.h"
#include <cassert>
using namespace esphome;
int main(){
 cgdn1_pm::Cgdn1Pm p; GPIOPin pin; pmsa003i::PMSA003IComponent reader;
 sensor::Sensor a,b,c;p.set_reader(&reader);p.set_enable_pin(&pin);p.set_sensors(&a,&b,&c);
 p.set_enabled(false);assert(pin.writes==0); // restored OFF must not break initial reader probe
 p.setup();assert(!pin.value && !reader.running && !p.ready() && !p.has("pm_warmup"));
 assert(std::isnan(a.state)&&std::isnan(b.state)&&std::isnan(c.state));
 p.set_enabled(true);assert(pin.value && !reader.running && !p.ready() && p.delay_of("pm_warmup")==30000);
 p.set_enabled(false);p.fire("pm_warmup");assert(!pin.value && !reader.running && reader.updates==0);
 p.set_enabled(true);p.fire("pm_warmup");assert(pin.value && reader.running && p.ready() && reader.updates==1);
 p.set_enabled(true);assert(!p.has("pm_warmup") && reader.updates==1); // same-state request is idempotent
 p.set_enabled(false);assert(!reader.running && std::isnan(a.state));
 reader.failed=true;p.set_enabled(true);p.fire("pm_warmup");assert(!reader.running && !p.ready());
 // A fresh install stays ON but also waits for warmup before polling.
 cgdn1_pm::Cgdn1Pm q; q.set_reader(&reader);q.set_enable_pin(&pin);q.set_sensors(&a,&b,&c);
 reader.failed=false;q.setup();assert(pin.value&&!reader.running&&!q.ready());q.fire("pm_warmup");assert(q.ready());
}
''')
    cc = shutil.which("c++"); assert cc, "host C++ compiler is required"
    exe = tmp_path / "test"
    subprocess.run([cc,"-std=c++17","-Wall","-Wextra","-Werror",str(source),"-I",str(tmp_path),
                    "-I",str(ROOT/"components/cgdn1_pm"),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)


def test_pm_duty_cycle(tmp_path):
    """Periodic mode: one reading per cycle, module off in between, last values kept, then stale."""
    write_fakes(tmp_path)
    source = tmp_path / "cycle.cpp"
    source.write_text(r'''
#include "cgdn1_pm.h"
#include <cassert>
using namespace esphome;
int main(){
 cgdn1_pm::Cgdn1Pm p; GPIOPin pin; pmsa003i::PMSA003IComponent reader;
 sensor::Sensor a,b,c; reader.out=&a; reader.pm=12;
 p.set_reader(&reader);p.set_enable_pin(&pin);p.set_sensors(&a,&b,&c);
 p.set_cycle_ms(1000);assert(p.cycle_ms()==60000);           // never shorter than 2 x warm-up
 p.set_cycle_ms(300000);p.setup();
 assert(pin.value && !reader.running && !p.ready() && p.delay_of("pm_warmup")==30000);   // warming up
 p.fire("pm_warmup");                                         // first reading
 assert(p.ready() && reader.updates==1 && a.state==12 && !pin.value && !reader.running);
 assert(p.has("pm_cycle") && p.delay_of("pm_cycle")==270000 && p.has("pm_stale") && p.delay_of("pm_stale")==900000);
 p.fire("pm_cycle");                                          // next round: power on again
 assert(pin.value && p.ready() && a.state==12);               // old value kept while warming up
 reader.pm=14;p.fire("pm_warmup");assert(a.state==14 && !pin.value && reader.updates==2);
 p.fire("pm_stale");assert(!p.ready() && std::isnan(a.state)); // cycle broke: values go unavailable
 p.set_enabled(false);assert(!pin.value && !p.has("pm_cycle") && !p.has("pm_warmup") && !p.ready());
 p.set_enabled(true);p.fire("pm_warmup");assert(p.ready());
 p.set_cycle_ms(0);assert(!p.ready() && pin.value && !p.has("pm_cycle") && !p.has("pm_stale")); // back to continuous
 p.fire("pm_warmup");assert(p.ready() && reader.running);
 reader.failed=true;p.set_cycle_ms(300000);p.fire("pm_warmup");assert(!p.ready() && !pin.value && !p.has("pm_cycle")); // failed probe: no cycling
}
''')
    cc = shutil.which("c++"); assert cc
    exe = tmp_path / "cycle"
    subprocess.run([cc,"-std=c++17","-Wall","-Wextra","-Werror",str(source),"-I",str(tmp_path),
                    "-I",str(ROOT/"components/cgdn1_pm"),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
