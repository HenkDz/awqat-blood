import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync, rmdirSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { join, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

// Extract adhan@4.4.6 (npm pack) into the supplied scratch parent before invoking this test.
const [, , adhanDirectory, scratchParent] = process.argv;
assert(adhanDirectory && scratchParent, 'Usage: node tests.mjs ADHAN_PACKAGE_DIR SCRATCH_DIR');
const load = createRequire(import.meta.url);
const adhanRoot = resolve(adhanDirectory);
assert.equal(load(join(adhanRoot, 'package.json')).version, '4.4.6');
const { CalculationMethod, Coordinates, PrayerTimes, Madhab, HighLatitudeRule } =
    load(join(adhanRoot, 'lib', 'cjs', 'Adhan.js'));
const exe = fileURLToPath(new URL('dist/Awqat.exe', import.meta.url));
const prayers = ['fajr', 'sunrise', 'dhuhr', 'asr', 'maghrib', 'isha'];

const methods = [
    null,
    CalculationMethod.MuslimWorldLeague,
    CalculationMethod.NorthAmerica,
    CalculationMethod.Egyptian,
    CalculationMethod.Karachi,
    CalculationMethod.UmmAlQura,
    CalculationMethod.Kuwait,
];
const rules = [HighLatitudeRule.MiddleOfTheNight, HighLatitudeRule.SeventhOfTheNight, HighLatitudeRule.TwilightAngle];
const publicCases = [
    ['Cairo', 2027, 1, 1, 30.0444, 31.2357, 3, 0, 0],
    ['Karachi', 2027, 8, 10, 24.8607, 67.0011, 4, 0, 1],
    ['Mecca', 2027, 10, 1, 21.3891, 39.8579, 5, 0, 0],
    ['Kuwait City', 2027, 2, 27, 29.3759, 47.9774, 6, 0, 0],
    ['Cape Town', 2027, 12, 21, -33.9249, 18.4241, 1, 0, 0],
    ['Auckland', 2027, 1, 2, -36.8485, 174.7633, 1, 0, 0],
    ['London', 2027, 6, 21, 51.5074, -0.1278, 1, 1, 0],
    ['Oslo', 2027, 6, 21, 59.9139, 10.7522, 1, 2, 0],
    ['Reykjavik', 2027, 6, 21, 64.1466, -21.9426, 1, 0, 0],
];
const ny = [40.7128, -74.006, 2, 0, 0];
const dst = [
    ['New York before spring DST', 2027, 3, 13, ...ny],
    ['New York after spring DST', 2027, 3, 14, ...ny],
    ['New York before fall DST', 2027, 11, 6, ...ny],
    ['New York after fall DST', 2027, 11, 7, ...ny],
];
const polar = ['Tromsø polar day', 2027, 6, 21, 69.6492, 18.9553, 1, 0, 0];
const polarNight = ['Tromsø polar night', 2027, 12, 21, 69.6492, 18.9553, 1, 0, 0];
const scratch = mkdtempSync(join(resolve(scratchParent), 'awqat-tests-'));

function readDates(cases, zone) {
    const input = join(scratch, 'input.txt');
    const output = join(scratch, 'output.txt');
    writeFileSync(input, cases.map(([, ...values]) => values.join(' ')).join('\n') + '\n');
    const args = zone ? ['--calculate-zone', input, output, zone] : ['--calculate', input, output];
    const result = spawnSync(exe, args, { timeout: 10000 });
    assert.equal(result.status, 0, result.error?.message);
    return readFileSync(output, 'utf8').trim().split(/\r?\n/);
}

function reference(row, timezone) {
    const [, y, m, d, lat, lon, method, rule, school] = row;
    const midnight = Date.UTC(y, m - 1, d);
    const params = methods[method]();
    params.madhab = school ? Madhab.Hanafi : Madhab.Shafi;
    params.highLatitudeRule = rules[rule];
    const times = new PrayerTimes(new Coordinates(lat, lon), new Date(y, m - 1, d), params);
    const wall = timezone && new Intl.DateTimeFormat('en-GB', {
        timeZone: timezone, timeStyle: 'short', hourCycle: 'h23',
    });
    return prayers.map(name => {
        const utcMinute = Math.round(times[name].getTime() / 60000);
        if (!wall) return utcMinute - midnight / 60000;
        const [hour, minute] = wall.format(utcMinute * 60000).split(':').map(Number);
        return hour * 60 + minute;
    });
}

function compare(cases, lines, timezone) {
    assert.equal(lines.length, cases.length);
    let maximum = 0;
    cases.forEach((row, i) => {
        const actual = lines[i].split(' ').map(Number);
        const expected = reference(row, timezone);
        assert.equal(actual.length, prayers.length, row[0]);
        for (const [j, minute] of expected.entries()) {
            const delta = Math.abs(actual[j] - minute);
            assert(delta <= 1, `${row[0]} ${prayers[j]} differs by ${delta} minutes`);
            maximum = Math.max(maximum, delta);
        }
    });
    return maximum;
}

try {
    const utc = [...publicCases, ...dst];
    const maximum = compare(utc, readDates(utc));
    const dstMaximum = compare(dst, readDates(dst, 'Eastern Standard Time'), 'America/New_York');
    assert.deepEqual(readDates([polar, polarNight]), ['unavailable', 'unavailable']);
    console.log(`Adhan JS 4.4.6: ${utc.length} UTC cases, ${dst.length} Windows DST cases, 2 polar cases. Maximum delta: ${Math.max(maximum, dstMaximum)} min.`);
} finally {
    for (const name of ['input.txt', 'output.txt']) rmSync(join(scratch, name), { force: true });
    rmdirSync(scratch);
}
