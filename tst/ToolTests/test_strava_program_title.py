#!/usr/bin/env python3
"""Compile and exercise the title formatter from homeform.cpp against Qt Core."""
import pathlib
import shlex
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]


class StravaProgramTitleTest(unittest.TestCase):
    def test_title_lifecycle_wiring(self):
        source = (ROOT / 'src/homeform.cpp').read_text()
        zwo = source.split('void homeform::trainprogram_zwo_loaded', 1)[1].split('void homeform::gpx_save_clicked', 1)[0]
        save = source.split('void homeform::fit_save_clicked()', 1)[1].split('void homeform::strava_upload_file_prepare()', 1)[0]
        prepare = source.split('void homeform::strava_upload_file_prepare()', 1)[1].split('void homeform::gpx_open_clicked', 1)[0]
        self.assertIn('trainProgram->title = obj[QStringLiteral("name")].toString();', zwo)
        self.assertIn('lastFitTrainingProgramTitle = stopped ? stoppedTrainingProgramTitle', save)
        self.assertIn('strava_upload_file(fitfile, lastFitFileSaved, lastFitTrainingProgramTitle, true);', prepare)
        self.assertIn('lastFitActivityName = stopped ? stoppedActivityName : stravaPelotonActivityName;', save)
        self.assertIn('lastFitInstructorName = stopped ? stoppedInstructorName : stravaPelotonInstructorName;', save)
        self.assertLess(save.index('lastFitTrainingProgramTitle ='), save.index('strava_upload_file_prepare();'))

    def test_saved_title_lifecycle(self):
        source = (ROOT / 'src/homeform.cpp').read_text()
        stop = source.split('void homeform::Stop()', 1)[1].split('void homeform::Lap()', 1)[0]
        save = source.split('void homeform::fit_save_clicked()', 1)[1].split('void homeform::strava_upload_file_prepare()', 1)[0]
        zwo = source.split('void homeform::trainprogram_zwo_loaded', 1)[1].split('void homeform::gpx_save_clicked', 1)[0]
        def statement(text, marker):
            start = text.index(marker)
            return text[start:text.index(';', start) + 1]
        stop_title = statement(stop, 'stoppedTrainingProgramTitle =')
        save_title = statement(save, 'lastFitTrainingProgramTitle =')
        load_title = statement(zwo, 'trainProgram->title =')
        code = '''#include <QString>\n#include <QJsonDocument>\n#include <QJsonObject>\n#include <QList>\n#include <cassert>\n
struct Program { QString title; QList<int> rows; };
int main() {
    Program p; Program *trainProgram = &p;
    QString stoppedTrainingProgramTitle, lastFitTrainingProgramTitle;
    bool stopped = false;
    QJsonObject obj = QJsonDocument::fromJson(R"({"name":"Intervals"})").object();
''' + load_title + '''
    p.rows.append(1);
''' + save_title + '''
    assert(lastFitTrainingProgramTitle == "Intervals");
    p.title = "Next program";
    assert(lastFitTrainingProgramTitle == "Intervals");
''' + stop_title + '''
    stopped = true; p.rows.clear();
''' + save_title + '''
    assert(lastFitTrainingProgramTitle == "Next program");
    stopped = false; stoppedTrainingProgramTitle.clear(); p.title = "New";
    assert(lastFitTrainingProgramTitle == "Next program");
''' + save_title + '''
    assert(lastFitTrainingProgramTitle.isEmpty());
}
'''
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory)
            (path / 'test.cpp').write_text(code)
            flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', '--libs', 'Qt5Core'], text=True))
            subprocess.run(['c++', '-std=c++11', '-fPIC', str(path / 'test.cpp'), '-o', str(path / 'test')] + flags, check=True)
            subprocess.run([str(path / 'test')], check=True)

    def test_json_to_file_replacement_and_deferred_stop(self):
        source = (ROOT / 'src/homeform.cpp').read_text()
        load = source.split('void homeform::trainprogram_open_clicked', 1)[1].split('void homeform::', 1)[0]
        stop = source.split('void homeform::Stop()', 1)[1].split('void homeform::Lap()', 1)[0]
        save = source.split('void homeform::fit_save_clicked()', 1)[1].split('void homeform::strava_upload_file_prepare()', 1)[0]
        upload = source.split('bool homeform::strava_upload_file(', 1)[1]
        def statement(text, marker):
            start = text.index(marker)
            return text[start:text.index(';', start) + 1]
        replacement = statement(load, 'trainProgram->title =')
        stop_name = statement(stop, 'stoppedActivityName =')
        stop_instructor = statement(stop, 'stoppedInstructorName =')
        stop_stale = statement(stop, 'stoppedActivityNameFromJsonProgram =')
        save_name = statement(save, 'lastFitActivityName =')
        save_instructor = statement(save, 'lastFitInstructorName =')
        save_stale = statement(save, 'lastFitActivityNameFromJsonProgram =')
        predicate = statement(upload, 'const bool jsonProgramName =')
        start = source.index('QString stravaProgramTitle(')
        formatter = source[start:source.index('\n}', start) + 2]
        code = '''#include <QString>\n#include <QFileInfo>\n#include <cassert>\n''' + formatter + '''
struct Program { QString title; };\nint main() {
    Program p; Program *trainProgram = &p;
    p.title = "Old JSON";
    bool activityNameFromJsonProgram = true;
    QString stravaPelotonActivityName = "Old JSON", stravaPelotonInstructorName;
    bool stoppedActivityNameFromJsonProgram = false, lastFitActivityNameFromJsonProgram = false;
    QString stoppedActivityName, stoppedInstructorName, lastFitActivityName, lastFitInstructorName;
    struct File { QString fileName() { return "New file.zwo"; } } file;
''' + replacement + '''
''' + stop_name + '\n' + stop_instructor + '\n' + stop_stale + '''
    stravaPelotonActivityName = "Later Peloton"; stravaPelotonInstructorName = "Instructor";
    activityNameFromJsonProgram = false;
    bool stopped = true;
''' + save_name + '\n' + save_instructor + '\n' + save_stale + '''
    assert(lastFitActivityName == "Old JSON" && lastFitInstructorName.isEmpty());
    QString workoutActivityName = lastFitActivityName, workoutInstructorName = lastFitInstructorName;
    bool savedActivityNameFromJsonProgram = lastFitActivityNameFromJsonProgram;
    QString programTitle = p.title;
    bool programTitleEnabled = true;
''' + predicate + '''
    assert(jsonProgramName);
    assert(stravaProgramTitle(" Ride", " #QZ", programTitleEnabled, jsonProgramName, programTitle) == " Ride - New file #QZ");
    programTitleEnabled = false;
''' + predicate.replace('const bool jsonProgramName', 'const bool disabledIsJson') + '''
    assert(!disabledIsJson && !workoutActivityName.isEmpty());
    workoutActivityName = "New file"; workoutInstructorName.clear(); savedActivityNameFromJsonProgram = false;
    programTitleEnabled = true;
''' + predicate.replace('const bool jsonProgramName', 'const bool pelotonIsJson') + '''
    assert(!pelotonIsJson);
}
'''
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory)
            (path / 'test.cpp').write_text(code)
            flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', '--libs', 'Qt5Core'], text=True))
            subprocess.run(['c++', '-std=c++11', '-fPIC', str(path / 'test.cpp'), '-o', str(path / 'test')] + flags, check=True)
            subprocess.run([str(path / 'test')], check=True)

    def test_title_formatter(self):
        source = (ROOT / 'src/homeform.cpp').read_text()
        start = source.find('QString stravaProgramTitle(')
        self.assertNotEqual(start, -1, 'Strava program title formatter missing')
        end = source.index('\n}', start) + 2
        function = source[start:end]
        code = '''#include <QString>\n#include <cassert>\n''' + function + '''
int main() {
    assert(stravaProgramTitle(" Ride", " #QZ", false, true, "Intervals") == " Ride #QZ");
    assert(stravaProgramTitle(" Ride", " #QZ", true, true, "Intervals") == " Ride - Intervals #QZ");
    assert(stravaProgramTitle(" Ride", " #QZ", true, false, "Intervals") == " Ride #QZ");
    assert(stravaProgramTitle(" Ride", " #QZ", true, true, "  ") == " Ride #QZ");
}
'''
        with tempfile.TemporaryDirectory() as directory:
            path = pathlib.Path(directory)
            (path / 'test.cpp').write_text(code)
            flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', '--libs', 'Qt5Core'], text=True))
            subprocess.run(['c++', '-std=c++11', '-fPIC', str(path / 'test.cpp'), '-o', str(path / 'test')] + flags, check=True)
            subprocess.run([str(path / 'test')], check=True)


if __name__ == '__main__':
    unittest.main()
