#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# One-off migration: an InfoPanel 1.x profile (the extracted .infopanel zip) -> a Sensorlane profile.
#
#   import_infopanel_v1.py <folder with Profile.xml, DisplayItems.xml, assets/> <output folder> <sensorlane binary>
#
# Groups are flattened (1.x draws group children at their own X/Y). Sensor names are mapped to this
# machine's sensor keys; anything not mapped, or only guessed, is listed in report.txt so it can be
# fixed in the editor. Standard library only.
import os, re, shutil, subprocess, sys
import xml.etree.ElementTree as ET

XSI_TYPE = '{http://www.w3.org/2001/XMLSchema-instance}type'
NCT = 'hwmon/nct6799@nct6775.656'
AMD = 'hwmon/amdgpu@0000:03:00.0'

# Exact matches by the 1.x sensor name, verified against this machine's list.
EXACT = {
    'CPU (Tctl/Tdie)': 'hwmon/k10temp@0000:00:18.3/temp1',
    'Load': 'cpu/total',
    'CPU Total': 'cpu/total',
    'Clock Cores (Average)': 'cpufreq/avg',
    'RAM Load': 'mem/used_percent',
    'GPU Temperature': AMD + '/temp1',
    'GPU Hot Spot Temperature': AMD + '/temp2',
    'GPU Utilization': 'gpu/0000:03:00.0/busy_percent',
    'GPU Clock': AMD + '/freq1',
    'GPU Memory Clock': AMD + '/freq2',
    'GPU Voltage': AMD + '/in0',
    'GPU Memory Used': 'gpu/0000:03:00.0/vram_used_gib',
    'GPU Power': AMD + '/power1',
    'GPU': AMD + '/fan1',
}
# Best guesses: the fans and one voltage are named by the 1.x board driver, not by the chip's labels.
GUESS = {
    'TOP Fan': NCT + '/fan1',
    'Side/back fans': NCT + '/fan2',
    'BOT Fans': NCT + '/fan3',
    'Pump FAN': NCT + '/fan4',
    'Voltage VDDCR_SOC': NCT + '/in2',
}
# The drive letters of the template, as the user confirmed them: C is the system drive (nvme1n1),
# V is sdb, S/T is sda, R is nvme2n1. Their columns (the X of each letter's label) place the temperatures.
DISK_BY_LETTER = {'C': 'nvme1n1', 'V': 'sdb', 'S/T': 'sda', 'R': 'nvme2n1'}
DISK_COLUMN_X = {264: 'C', 329: 'V', 393: 'S/T', 458: 'R'}
DISK_TEMP_KEY = {
    'sda': 'hwmon/drivetemp@0000:0e:00.0~ata1/temp1',
    'sdb': 'hwmon/drivetemp@0000:0e:00.0~ata2/temp1',
    'nvme1n1': 'hwmon/nvme@0000:04:00.0/temp1',
    'nvme2n1': 'hwmon/nvme@0000:0f:00.0/temp1',
}
# CPU package power needs the root step (scripts/root/install-root-sensors.sh); NVMe life comes through UDisks.
# Only the NVMe drives have a life counter; the two hard drives (V, S/T) do not.
LIFE_KEY = {'nvme1n1': 'smart/nvme1n1/life_remaining', 'nvme2n1': 'smart/nvme2n1/life_remaining'}
UNMAPPED_NOTE = {
    'Drive Remaining Life': 'a hard drive has no life counter',
}
UNIT_DECIMALS = {'%': 0, 'RPM': 0, 'MHz': 0, '°': 0, '°C': 0, 'W': 0, 'w': 0, 'V': 2, 'GB': 1, 'h': 0}


def clean_unit(unit):
    return (unit or '').strip()


def cpu_threads(core_index):
    """The two logical CPUs of physical core N, from the topology (T0, T1)."""
    path = '/sys/devices/system/cpu/cpu%d/topology/thread_siblings_list' % core_index
    try:
        ids = sorted(int(x) for x in open(path).read().replace('-', ',').split(',') if x.strip())
    except OSError:
        return None
    return ids[0], (ids[1] if len(ids) > 1 else ids[0])


class Importer:
    def __init__(self, sensorlane, known_keys):
        self.known = known_keys
        self.report = []        # (status, item, detail)
        self.used_ids = set()
        self.sensorlane = sensorlane

    def key_for(self, name, plugin_id, libre_id, x=0):
        m = re.match(r'Disk (C|V|S/T|R)$', name)
        if m:
            return 'disk/%s/busy_percent' % DISK_BY_LETTER[m.group(1)], 'exact'
        if name == 'CPU Package Power':
            return 'power/cpu_package', 'exact'
        if name == 'Drive Remaining Life':
            letter = min(DISK_COLUMN_X, key=lambda c: abs(c - x))
            return LIFE_KEY.get(DISK_BY_LETTER[DISK_COLUMN_X[letter]]), 'exact'
        if name == 'Drive Temperature':
            letter = min(DISK_COLUMN_X, key=lambda c: abs(c - x))
            return DISK_TEMP_KEY[DISK_BY_LETTER[DISK_COLUMN_X[letter]]], 'exact'
        m = re.match(r'Core (\d+) T([01]) Usage$', name)
        if m:
            pair = cpu_threads(int(m.group(1)))
            if pair:
                cpu = pair[int(m.group(2))]
                return 'cpu/core%d' % cpu, 'exact'
            return None, 'unmapped'
        if plugin_id and 'home-assistant-plugin' in plugin_id:
            segment = plugin_id.rsplit('/', 1)[-1]
            return 'ha/' + segment.replace('-', '.', 1), 'exact'
        base = name[:-len(' Shadow')] if name.endswith(' Shadow') else name  # a shadow copy has its source's sensor
        if base in EXACT:
            return EXACT[base], 'exact'
        if base in GUESS:
            return GUESS[base], 'guess'
        return None, 'unmapped'

    def unique_id(self, base):
        base = re.sub(r'[^A-Za-z0-9_.-]+', '_', base).strip('_')[:50] or 'item'
        candidate, n = base, 2
        while candidate in self.used_ids:
            candidate = '%s_%d' % (base, n)
            n += 1
        self.used_ids.add(candidate)
        return candidate

    def convert(self, element, out, font_scale):
        kind = (element.get(XSI_TYPE) or '').replace('DisplayItem', '')
        name = element.findtext('Name') or ''
        if kind == 'Group':
            children = element.find('DisplayItems')
            for child in (list(children) if children is not None else []):
                self.convert(child, out, font_scale)
            return
        if kind == 'Image':
            out['_image'] = name
            return
        x = float(element.findtext('X') or 0)
        y = float(element.findtext('Y') or 0)
        w = float(element.findtext('Width') or 0)
        h = float(element.findtext('Height') or 0)
        size = float(element.findtext('FontSize') or 12) * font_scale
        item = {
            'id': self.unique_id(name or kind),
            'name': name,
            'x': x, 'y': y,
            'visible': (element.findtext('Hidden') or 'false').lower() != 'true',
        }
        color = element.findtext('Color') or '#FFFFFFFF'
        plugin = element.findtext('PluginSensorId') or ''
        libre = element.findtext('LibreSensorId') or ''
        unit = clean_unit(element.findtext('Unit'))
        decimals = UNIT_DECIMALS.get(unit, 1)

        if kind == 'Text':
            # 1.x Text items show their own name.
            item.update({'kind': 'text', 'text': name, 'w': w or 200, 'h': h or size * 1.6,
                         'font': {'family': 'Inter', 'size': size, 'bold': _true(element, 'Bold')},
                         'color': color, 'align': _align(element)})
            self.report.append(('ok', name, 'static text'))
        elif kind == 'Clock':
            item.update({'kind': 'text', 'text': '{value}', 'w': w or 200, 'h': h or size * 1.6,
                         'binding': {'key': 'clock/time', 'stat': 'now'},
                         'font': {'family': 'Inter', 'size': size, 'bold': _true(element, 'Bold')},
                         'color': color, 'align': _align(element)})
            self.report.append(('ok', name, 'clock/time (h:mm:ss AM/PM)'))
        elif kind == 'Sensor':
            key, status = self.key_for(name, plugin, libre, x)
            text = '{value}{unit}' if unit else '{value}'
            item.update({'kind': 'text', 'text': text, 'unit': unit, 'decimals': decimals,
                         'w': w or 160, 'h': h or size * 1.6,
                         'font': {'family': 'Inter', 'size': size, 'bold': _true(element, 'Bold')},
                         'color': color, 'align': _align(element)})
            self._bind(item, key, status, name)
        elif kind in ('Bar', 'Graph'):
            key, status = self.key_for(name, plugin, libre, x)
            maxv = float(element.findtext('MaxValue') or 100)
            minv = float(element.findtext('MinValue') or 0)
            item.update({'kind': 'bar' if kind == 'Bar' else 'graph', 'w': w or 20, 'h': h or 20,
                         'min': minv, 'max': maxv, 'unit': unit, 'decimals': decimals,
                         'fill': color, 'background': '#00000000'})
            if kind == 'Bar':
                item['vertical'] = item['h'] > item['w']
            else:
                item['area'] = False
            self._bind(item, key, status, name)
        else:
            self.report.append(('skipped', name, '1.x type %s is not ported' % kind))
            return
        out['items'].append(item)

    def _bind(self, item, key, status, name):
        if key is None:
            self.report.append(('unmapped', name, UNMAPPED_NOTE.get(name, 'no sensor on this machine')))
            return
        if key and status in ('exact', 'guess') and key in self.known:
            item['binding'] = {'key': key, 'stat': 'now'}
            if status == 'guess':
                self.report.append(('guess', name, '%s (check it in the editor)' % key))
            else:
                self.report.append(('ok', name, key))
        elif key and status in ('exact', 'guess'):
            self.report.append(('missing', name, '%s is not on this machine' % key))
        else:
            note = UNMAPPED_NOTE.get(name, 'no sensor mapped')
            self.report.append(('unmapped', name, note))


def _true(element, name):
    return (element.findtext(name) or '').lower() == 'true'


def _align(element):
    if _true(element, 'CenterAlign'):
        return 'center'
    if _true(element, 'RightAlign'):
        return 'right'
    return 'left'


def known_keys(sensorlane):
    out = subprocess.run([sensorlane, '--list-sensors'], capture_output=True, text=True, check=True).stdout
    return {line.split('\t', 1)[0] for line in out.splitlines()[1:] if '\t' in line}


def main():
    source, target, sensorlane = sys.argv[1], sys.argv[2], sys.argv[3]
    profile = ET.parse(os.path.join(source, 'Profile.xml')).getroot()
    width = int(profile.findtext('Width'))
    height = int(profile.findtext('Height'))
    font_scale = float(profile.findtext('FontScale') or 1.0)
    background = profile.findtext('BackgroundColor') or '#FF000000'
    items_root = ET.parse(os.path.join(source, 'DisplayItems.xml')).getroot()

    os.makedirs(target, exist_ok=True)
    imp = Importer(sensorlane, known_keys(sensorlane))
    out = {'items': [], '_image': None}
    for element in items_root.findall('DisplayItem'):
        imp.convert(element, out, font_scale)

    doc = {
        'format': 'sensorlane.profile/1',
        'name': profile.findtext('Name') or 'Imported',
        'width': width, 'height': height,
        'background': background,
        'items': out['items'],
    }
    if out.get('_image'):
        src = os.path.join(source, 'assets', out['_image'])
        if os.path.exists(src):
            shutil.copy(src, os.path.join(target, out['_image']))
            doc['backgroundImage'] = out['_image']  # relative: the profile's own folder
            doc['backgroundFit'] = 'stretch'
            imp.report.append(('ok', out['_image'], 'picture, background (stretch)'))
        else:
            imp.report.append(('missing', out['_image'], 'picture file not in the zip'))
    import json
    with open(os.path.join(target, 'profile.json'), 'w', encoding='utf-8') as f:
        json.dump(doc, f, indent=2, ensure_ascii=False)
    counts = {}
    for status, _, _ in imp.report:
        counts[status] = counts.get(status, 0) + 1
    with open(os.path.join(target, 'report.txt'), 'w', encoding='utf-8') as f:
        f.write('Imported %d items from %s\n' % (len(out['items']), source))
        f.write('  ' + ', '.join('%s: %d' % kv for kv in sorted(counts.items())) + '\n\n')
        for status in ('unmapped', 'guess', 'missing', 'skipped', 'ok'):
            rows = [r for r in imp.report if r[0] == status]
            if rows:
                f.write('== %s (%d)\n' % (status, len(rows)))
                for _, name, detail in rows:
                    f.write('  %-30s %s\n' % (name, detail))
                f.write('\n')
    print('written: %s/profile.json and report.txt' % target)
    print('  ' + ', '.join('%s: %d' % kv for kv in sorted(counts.items())))


if __name__ == '__main__':
    main()
