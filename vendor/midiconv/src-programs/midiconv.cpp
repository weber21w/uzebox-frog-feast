/*

  midiconv.cpp

  Copyright (c) 2017 Matt Pandina, Copyright (c) 2009 Alec Bourque
  All rights reserved.

  This file is part of the Uzebox (tm) project.

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful, but
  WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
  General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.

*/

#include "Options.h"
#include "MidiFile.h"
#include <iostream>
#include <iomanip>
#include <fstream>
#include <sstream>
#include <stdlib.h>
#include <string>
#include <vector>

using namespace std;

Options options;

struct SongOptions {
	double factor;
	std::string varname;
	int start;
	int end;
	bool debug;
	bool no1, no2, no3, no4, no5;
	bool append;
};

static SongOptions makeSongOptionsFromGlobal()
{
	SongOptions so;
	so.factor = options.getDouble("factor");
	so.varname = options.getString("varname");
	so.start  = options.getInteger("start");
	so.end    = options.getInteger("end");
	so.debug  = options.getBoolean("debug");
	so.no1    = options.getBoolean("no1");
	so.no2    = options.getBoolean("no2");
	so.no3    = options.getBoolean("no3");
	so.no4    = options.getBoolean("no4");
	so.no5    = options.getBoolean("no5");
	so.append = options.getBoolean("append");
	return so;
}

void checkOptions(Options& opts);
void usage(const string& command);
void convertSong(const string& infile, const string& outfile, const SongOptions& songOpts);
void setEventTick(MidiEvent* mev, double tempo, int &tickDiff, bool &first, double factor);
int writeInc(MidiFile& mf, const char* aFile, const char* varname, bool append);
int writeInc(MidiFile& mf, const string& aFile, const string& varname, bool append);
int writeInc(MidiFile& mf, ostream& out, const char* varname);
void debugPrint(MidiFile& mf, ostream& out);
void processConfig(const string& cfgfile);

static string trim(const string& s)
{
  size_t start = 0;
  while (start < s.size() &&
         (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
    start++;

  size_t end = s.size();
  while (end > start &&
         (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n'))
    end--;

  return s.substr(start, end - start);
}

int main(int argc, char** argv)
{
  cout << "Uzebox (tm) C++ MIDI converter 1.0" << endl;
  cout << "(c) 2017 Matt Pandina, (c) 2009 Alec Bourque" << endl;
  cout << "Built using: Midifile (c) 1999-2015, Craig Stuart Sapp. All rights reserved." << endl;
  cout << "This tool is released under the GNU GPL V3." << endl << endl;

  options.setOptions(argc, argv);
  checkOptions(options);

  string cfgfile = options.getString("cfg");

  if (!cfgfile.empty()) { // config-file mode: multiple conversions in one run
    processConfig(cfgfile);
  } else { // classic mode: single INFILE / OUTFILE
      SongOptions songOpts = makeSongOptionsFromGlobal();
      // varname already set from global
      convertSong(options.getArg(1), options.getArg(2), songOpts);
  }

  cout << "Done!" << endl;
  return 0;
}

void checkOptions(Options& opts)
{
  opts.define("h|help=b", "Display this help text");
  opts.define("f|factor=d:30.0", "Speed correction factor (double). Defaults to 30.");
  opts.define("v|varname=s:midisong", "Variable name used in the include file. Defaults to 'midisong'");
  opts.define("s|start=i:-1", "Force a loop start (specified in ticks). Any existing loop start in the input will be discarded.");
  opts.define("e|end=i:-1", "Force a loop end (specified in tick). Any existing loop end in the input will be discarded.");
  opts.define("d|debug=b", "Print debugging information");
  opts.define("1|no1=b", "Include note off events for channel 1");
  opts.define("2|no2=b", "Include note off events for channel 2");
  opts.define("3|no3=b", "Include note off events for channel 3");
  opts.define("4|no4=b", "Include note off events for channel 4");
  opts.define("5|no5=b", "Include note off events for channel 5");
  opts.define("a|append=b", "Append to existing OUTFILE instead of overwriting");
  opts.define("C|cfg=s", "Config file listing multiple conversions");

  opts.process();

  bool useCfg = !opts.getString("cfg").empty();

  if (opts.getBoolean("help") ||
      (!useCfg && opts.getArgCount() != 2) ||
      (useCfg && opts.getArgCount() != 0)) {
    usage(opts.getCommand());
    exit(0);
  }

  if ((opts.getInteger("start") == -1 && opts.getInteger("end") != -1) ||
      (opts.getInteger("start") != -1 && opts.getInteger("end") == -1)) {
    cerr << "Error: invalid command arguments. Both start and end must be specified (or omitted)." << endl;
    exit(1);
  } else if ((opts.getInteger("start") >= opts.getInteger("end")) &&
             (opts.getInteger("start") != -1 && opts.getInteger("end") != -1)) {
    cerr << "Error: invalid command arguments. When specified, start must be smaller than end." << endl;
    exit(1);
  }
}

void usage(const string& command)
{
  cout <<
    "                                                                     \n"
    "Converts a MIDI song in format 0 or 1 to a Uzebox MIDI stream        \n"
    "outputted as a C include file.                                       \n"
    "                                                                     \n"
    "Usage: " << command << " [OPTION]... INFILE OUTFILE                  \n"
    "       " << command << " [OPTION]... -C CONFIG                       \n"
    "                                                                     \n"
    "Options:                                                             \n"
    "   -h, --help     Display this help text and exit                    \n"
    "   -f, --factor   Speed correction factor (double). Defaults to 30.  \n"
    "   -v, --varname  Variable name used in the include file. Defaults   \n"
    "                  to 'midisong'                                      \n"
    "   -s, --start    Force a loop start (specified in ticks). Any       \n"
    "                  existing loop start in the input will be discarded.\n"
    "   -e, --end      Force a loop end (specified in ticks). Any existing\n"
    "                  loop end in the input will be discarded.           \n"
    "   -d, --debug    Print debugging information                        \n"
    "   -1, --no1      Include note off events for channel 1              \n"
    "   -2, --no2      Include note off events for channel 2              \n"
    "   -3, --no3      Include note off events for channel 3              \n"
    "   -4, --no4      Include note off events for channel 4              \n"
    "   -5, --no5      Include note off events for channel 5              \n"
    "   -a, --append   Append to OUTFILE instead of overwriting it        \n"
    "   -C, --cfg      Process multiple conversions from a config file.   \n"
    "                  Each non-empty/non-comment line must be:           \n"
    "                    input.mid, output.inc, varname[, options...]     \n"
    "                  Example:                                           \n"
    "                    song1.mid, all.inc, song1, -f 30 -s 120 -e 960   \n"
    "                  Lines starting with '#' are comments.              \n"
    "                  Lines starting with ';' run a system() command     \n"
    "                  with the rest of the line.                         \n"
       << endl;
}

#define CONTROLLER_TREMOLO        92
#define CONTROLLER_TREMOLO_RATE  100
#define CONTROLLER_VOL             7
#define CONTROLLER_EXPRESSION     11

void convertSong(const string& infile, const string& outfile, const SongOptions& songOpts)
{
	int status;
	MidiFile midifile;

	status = midifile.read(infile);
	if (status == 0) {
		cerr << "Error: could not read MIDI file '" << infile << "'." << endl;
		exit(1);
	}

	if (songOpts.debug) {
		cout << "----------------------------------------------------------------------------" << endl;
		cout << "Before processing, '" << infile << "' contains:" << endl;
		debugPrint(midifile, cout);
		cout << "----------------------------------------------------------------------------" << endl;
	}

	// If the MIDI is a type 1, convert it into a type 0
	midifile.sortTracks();
	midifile.joinTracks();

	// Convert "8? ?? 40" MIDI messages into "9? ?? 00" messages
	for (int i = 0; i < midifile.getTrackCount(); i++) {
		for (int j = 0; j < midifile.getEventCount(i); j++) {
			if (!midifile[i][j].isNoteOff())
				continue;
			midifile[i][j].setCommandNibble(0x90);
			midifile[i][j].setParameters(midifile[i][j][1], 0);
		}
	}

	MidiFile newmidi;
	MidiEvent* mev;
	newmidi.setTicksPerQuarterNote(midifile.getTicksPerQuarterNote());

	int tempo = 60000000 / midifile.getTicksPerQuarterNote(); // initial tempo guess

	int tickDiff = 0;
	bool first = true;

	for (int track = 0; track < midifile.getTrackCount(); track++) {
		for (int i = 0; i < midifile[track].size(); i++) {
			mev = &midifile[track][i];

			if (mev->isMeta()) {
				if ((*mev)[1] == 0x06 && mev->getSize() != 4) {
					cerr << "Error: meta marker found that was not 1 character." << endl;
					exit(1);
				}
				if (mev->isTempo()) {
					// Midifile returns tempo in microseconds per quarter
					tempo = mev->getTempoMicro();
				} else if ((*mev)[1] == 0x06 && songOpts.start == -1) {
					// Only keep existing loop meta events if no forced start/end
					setEventTick(mev, tempo, tickDiff, first, songOpts.factor);
					newmidi[track].append(*mev);
				}
			} else {
				// Move percussion (channel 10 / index 9) to channel 4 (index 3)
				if (mev->getChannel() == 9)
					mev->setChannel(3);

				if (mev->isController()) {
					if ((*mev)[1] == CONTROLLER_VOL ||
					    (*mev)[1] == CONTROLLER_EXPRESSION ||
					    (*mev)[1] == CONTROLLER_TREMOLO ||
					    (*mev)[1] == CONTROLLER_TREMOLO_RATE) {
						setEventTick(mev, tempo, tickDiff, first, songOpts.factor);
						newmidi[track].append(*mev);
					}
				} else if (mev->isNoteOff()) {
					int chan = mev->getChannel();
					if ((songOpts.no1 && chan == 0) ||
					    (songOpts.no2 && chan == 1) ||
					    (songOpts.no3 && chan == 2) ||
					    (songOpts.no4 && chan == 3) ||
					    (songOpts.no5 && chan == 4)) {
						setEventTick(mev, tempo, tickDiff, first, songOpts.factor);
						newmidi[track].append(*mev);
					}
				} else if (mev->isNoteOn() || mev->getCommandNibble() == 0xC0) {
					// Note-on or program change
					setEventTick(mev, tempo, tickDiff, first, songOpts.factor);
					newmidi[track].append(*mev);
				}
			}
		}
	}

	// Add forced loop markers if requested
	if (songOpts.start != -1) {
		MidiEvent metaS;
		vector<uchar> dataS = {0xFF, 0x06, 0x01, 0x53}; // 'S'
		metaS.tick = songOpts.start;
		metaS.track = 0;
		metaS.setMessage(dataS);
		setEventTick(&metaS, tempo, tickDiff, first, songOpts.factor);
		newmidi[0].append(metaS);

		MidiEvent metaE;
		vector<uchar> dataE = {0xFF, 0x06, 0x01, 0x45}; // 'E'
		metaE.tick = songOpts.end;
		metaE.track = 0;
		metaE.setMessage(dataE);
		setEventTick(&metaE, tempo, tickDiff, first, songOpts.factor);
		newmidi[0].append(metaE);

		newmidi.sortTracks();
	}

	if (songOpts.debug) {
		cout << "After processing, '" << outfile << "' will contain:" << endl;
		debugPrint(newmidi, cout);
		cout << "----------------------------------------------------------------------------" << endl;
	}

	// write it out as a C include file
	writeInc(newmidi, outfile, songOpts.varname, songOpts.append);
}

void setEventTick(MidiEvent* mev, double tempo, int &tickDiff, bool &first, double factor)
{
	if (first && mev->tick != 0)
		tickDiff = mev->tick;

	double scaled = mev->tick - tickDiff;
	double scaledFactor = factor / (60000000.0 / tempo);
	scaled *= scaledFactor;
	mev->tick = (int)scaled;
	first = false;
}


int writeInc(MidiFile& mf, const char* aFile, const char* varname, bool append) {
  ios_base::openmode mode = ios::out;
  if (append)
    mode |= ios::app;
  else
    mode |= ios::trunc;

  fstream output(aFile, mode);
  if (!output.is_open()) {
    cerr << "Error: could not write: " << aFile << endl;
    return 0;
  }
  cout << "Outputting file: " << aFile << (append ? " (append)" : " (overwrite)") << endl;
  int rwstatus = writeInc(mf, output, varname);
  output.close();
  return rwstatus;
}

int writeInc(MidiFile& mf, const string& aFile, const string& varname, bool append) {
  return writeInc(mf, aFile.c_str(), varname.c_str(), append);
}

int writeInc(MidiFile& mf, ostream& out, const char* varname) {
  stringstream tempstream;
  mf.write(tempstream);
  int value = 0;
  int len = (int)tempstream.str().length();
  int wordcount = 1;
  out << "const char " << varname << "[] PROGMEM = {" << endl << "  ";

  // save default formatting
  ios init(0);
  init.copyfmt(out);

  // skip the midi header
  for (int i = 22; i < len; i++) {
    value = (unsigned char)tempstream.str()[i];
    out << "0x" << hex << setw(2) << setfill('0') << right << value;
    if (i < len - 1)
      out << "," << (wordcount % 12 ? " " : "\n  ");
    wordcount++;
  }
  out << '\n';

  // restore default formatting
  out.copyfmt(init);

  out << "};" << endl;
  out << "/* PROGMEM usage: " << len - 22 << " */" << endl;
  cout << "Size: " << len - 22 << " bytes" << endl;
  return 1;
}

void debugPrint(MidiFile& mf, ostream& out)
{
  // save default formatting
  ios init(0);
  init.copyfmt(out);

  int tracks = mf.getTrackCount();
  out << "TPQ: " << mf.getTicksPerQuarterNote() << endl;
  if (tracks > 1)
    out << "TRACKS: " << tracks << endl;
  for (int track = 0; track < tracks; track++) {
    if (tracks > 1)
      out << endl << "Track " << track << endl;
    for (int event = 0; event < mf[track].size(); event++) {
      out << dec << mf[track][event].tick;
      out << '\t' << hex;
      for (unsigned int i = 0; i < mf[track][event].size(); i++)
        out << setw(2) << setfill('0') << right << (int)mf[track][event][i] << ' ';
      out << endl;
    }
  }

  // restore default formatting
  out.copyfmt(init);
}

void processConfig(const string& cfgfile)
{
	ifstream cfg(cfgfile.c_str());
	if (!cfg.is_open()) {
		cerr << "Error: could not open config file '" << cfgfile << "'." << endl;
		exit(1);
	}

	string line;
	int lineNum = 0;
	int entries = 0;

	while (std::getline(cfg, line)) {
		lineNum++;

		// handle possible CR from CRLF
		if (!line.empty() && line[line.size() - 1] == '\r')
			line.erase(line.size() - 1);

		string t = trim(line);
		if (t.empty())
			continue;

		// comment line
		if (t[0] == '#') {
			continue;
		}

		// system() call line (starts with ';')
		if (t[0] == ';') {
			string cmd = trim(t.substr(1));
			if (!cmd.empty()) {
				cout << "User system call on line " << lineNum << ": [" << cmd << "]" << endl;
				int rc = system(cmd.c_str());
				if (rc == -1) {
					cerr << "Warning: system() failed for line " << lineNum << endl;
				} else if (rc != 0) {
					cerr << "Warning: system() returned non-zero (" << rc
					     << ") on line " << lineNum << endl;
				}
			}
			continue;
		}

		// Expected: input.mid, output.inc, varname[, options...]
		stringstream ss(t);
		string field;
		string inFile, outFile, varName;
		string extraOpts;
		int fieldCount = 0;

		while (std::getline(ss, field, ',')) {
			field = trim(field);
			if (field.empty())
				continue;

			if (fieldCount == 0) {
				inFile = field;
			} else if (fieldCount == 1) {
				outFile = field;
			} else if (fieldCount == 2) {
				varName = field;
			} else {
				if (!extraOpts.empty())
					extraOpts += ' ';
				extraOpts += field;
			}
			fieldCount++;
		}

		if (inFile.empty() || outFile.empty() || varName.empty()) {
			cerr << "Error: bad format in config file '" << cfgfile
			     << "' on line " << lineNum
			     << ". Expected: input.mid, output.inc, varname[, options...]" << endl;
			exit(1);
		}

		// Start from global defaults, then override per-line
		SongOptions songOpts = makeSongOptionsFromGlobal();
		songOpts.varname = varName;

		if (!extraOpts.empty()) {
			istringstream optStream(extraOpts);
			string tok;
			while (optStream >> tok) {
				// -f / --factor / -fNN / --factor=NN
				if (tok == "-f" || tok == "--factor") {
					double v;
					if (!(optStream >> v)) {
						cerr << "Error: missing value for -f/--factor on line "
						     << lineNum << endl;
						exit(1);
					}
					songOpts.factor = v;
				} else if (tok.rfind("-f", 0) == 0 && tok.size() > 2) {
					songOpts.factor = atof(tok.c_str() + 2);
				} else if (tok.rfind("--factor=", 0) == 0) {
					songOpts.factor = atof(tok.c_str() + 9);

				// -v / --varname / -vNAME / --varname=NAME
				} else if (tok == "-v" || tok == "--varname") {
					string v;
					if (!(optStream >> v)) {
						cerr << "Error: missing value for -v/--varname on line "
						     << lineNum << endl;
						exit(1);
					}
					songOpts.varname = v;
				} else if (tok.rfind("-v", 0) == 0 && tok.size() > 2) {
					songOpts.varname = tok.substr(2);
				} else if (tok.rfind("--varname=", 0) == 0) {
					songOpts.varname = tok.substr(10);

				// -s / --start / -sN / --start=N
				} else if (tok == "-s" || tok == "--start") {
					int v;
					if (!(optStream >> v)) {
						cerr << "Error: missing value for -s/--start on line "
						     << lineNum << endl;
						exit(1);
					}
					songOpts.start = v;
				} else if (tok.rfind("-s", 0) == 0 && tok.size() > 2) {
					songOpts.start = atoi(tok.c_str() + 2);
				} else if (tok.rfind("--start=", 0) == 0) {
					songOpts.start = atoi(tok.c_str() + 8);

				// -e / --end / -eN / --end=N
				} else if (tok == "-e" || tok == "--end") {
					int v;
					if (!(optStream >> v)) {
						cerr << "Error: missing value for -e/--end on line "
						     << lineNum << endl;
						exit(1);
					}
					songOpts.end = v;
				} else if (tok.rfind("-e", 0) == 0 && tok.size() > 2) {
					songOpts.end = atoi(tok.c_str() + 2);
				} else if (tok.rfind("--end=", 0) == 0) {
					songOpts.end = atoi(tok.c_str() + 6);

				// flags
				} else if (tok == "-d" || tok == "--debug") {
					songOpts.debug = true;
				} else if (tok == "-1" || tok == "--no1") {
					songOpts.no1 = true;
				} else if (tok == "-2" || tok == "--no2") {
					songOpts.no2 = true;
				} else if (tok == "-3" || tok == "--no3") {
					songOpts.no3 = true;
				} else if (tok == "-4" || tok == "--no4") {
					songOpts.no4 = true;
				} else if (tok == "-5" || tok == "--no5") {
					songOpts.no5 = true;
				} else if (tok == "-a" || tok == "--append") {
					songOpts.append = true;
				// ignored in config lines
				} else if (tok == "-h" || tok == "--help" ||
				           tok == "-C" || tok == "--cfg") {
					cerr << "Warning: option '" << tok
					     << "' is ignored in config line "
					     << lineNum << "." << endl;
				} else {
					cerr << "Warning: unknown option '" << tok
					     << "' on line " << lineNum
					     << " (ignored)." << endl;
				}
			}
		}

		// per-line start/end validation (same as global)
		if ((songOpts.start == -1 && songOpts.end != -1) ||
		    (songOpts.start != -1 && songOpts.end == -1)) {
			cerr << "Error: invalid start/end on config line " << lineNum
			     << ". Both start and end must be specified (or omitted)." << endl;
			exit(1);
		} else if ((songOpts.start >= songOpts.end) &&
		           (songOpts.start != -1 && songOpts.end != -1)) {
			cerr << "Error: invalid start/end on config line " << lineNum
			     << ". When specified, start must be smaller than end." << endl;
			exit(1);
		}

		cout << "==> " << inFile << " -> " << outFile
			<< " (var: " << songOpts.varname
			<< ", factor: " << songOpts.factor
			<< ", start: " << songOpts.start
			<< ", end: " << songOpts.end
			<< ", append: " << (songOpts.append ? "yes" : "no")
			<< ")" << endl;

		convertSong(inFile, outFile, songOpts);
		entries++;
	}

	if (entries == 0) {
		cerr << "Warning: no entries found in config file '" << cfgfile << "'." << endl;
	} else if (entries == 1) {
		cout << "== 1 entry total" << endl;
	} else {
		cout << "== " << entries << " entries total" << endl;
	}
}
