/*
# PostgreSQL Database Modeler (pgModeler)
#
# (c) Copyright 2006-2026 - Raphael Araújo e Silva <raphael@pgmodeler.io>
#
# DEVELOPMENT, MAINTENANCE AND COMMERCIAL DISTRIBUTION BY:
# Nullptr Labs Software e Tecnologia LTDA <contact@nullptrlabs.io>
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation version 3.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# The complete text of GPLv3 is at LICENSE file on source code root directory.
# Also, you can get the complete GNU General Public License at <http://www.gnu.org/licenses/>
*/

#include "pdfoutlinewriter.h"
#include <QRegularExpression>

bool PdfOutlineWriter::appendOutline(QIODevice &device, const std::vector<Entry> &entries)
{
	static const QRegularExpression startxref_rx("startxref\\s+(\\d+)\\s+%%EOF\\s*$"),
			size_rx("/Size\\s+(\\d+)"), root_rx("/Root\\s+(\\d+)\\s+0\\s+R"),
			info_rx("/Info\\s+\\d+\\s+0\\s+R"), id_rx("/ID\\s*\\[[^\\]]*\\]"),
			pages_rx("/Pages\\s+(\\d+)\\s+0\\s+R"), kids_rx("/Kids\\s*\\[([^\\]]*)\\]"),
			count_rx("/Count\\s+(\\d+)"), ref_rx("(\\d+)\\s+0\\s+R"), spaces_rx("\\s+");

	if(entries.empty())
		return true;

	qint64 file_size = device.size(), xref_pos = 0;
	QRegularExpressionMatch match;

	//The position of the cross-reference table is at the very end of the file
	if(!device.seek(std::max<qint64>(0, file_size - 1024)))
		return false;

	match = startxref_rx.match(QString::fromLatin1(device.readAll()));
	xref_pos = match.captured(1).toLongLong();

	if(!match.hasMatch() || !device.seek(xref_pos))
		return false;

	QString xref = QString::fromLatin1(device.readAll());
	qsizetype trailer_pos = xref.indexOf("trailer");

	if(!xref.startsWith("xref") || trailer_pos < 0)
		return false;

	//Reading the offsets of the objects: subsections of "first count" followed by "offset generation flag"
	QStringList tokens = xref.mid(4, trailer_pos - 4).split(spaces_rx, Qt::SkipEmptyParts);
	std::map<int, qint64> offsets;
	qsizetype idx = 0;

	while(idx + 1 < tokens.size())
	{
		int first = tokens[idx].toInt(), count = tokens[idx + 1].toInt();
		idx += 2;

		if(count < 0 || idx + (3 * static_cast<qsizetype>(count)) > tokens.size())
			return false;

		for(int obj = 0; obj < count; obj++, idx += 3)
		{
			if(tokens[idx + 2] == "n")
				offsets[first + obj] = tokens[idx].toLongLong();
		}
	}

	QString trailer = xref.mid(trailer_pos);
	QRegularExpressionMatch size_match = size_rx.match(trailer), root_match = root_rx.match(trailer);

	if(!size_match.hasMatch() || !root_match.hasMatch())
		return false;

	int next_id = size_match.captured(1).toInt(),
			catalog_id = root_match.captured(1).toInt();

	QString catalog = readDictionary(device, offsets[catalog_id], catalog_id);
	QRegularExpressionMatch pages_match = pages_rx.match(catalog);

	if(!pages_match.hasMatch() || catalog.contains("/Outlines"))
		return false;

	int pages_id = pages_match.captured(1).toInt();
	QString pages = readDictionary(device, offsets[pages_id], pages_id);
	std::vector<int> page_ids;

	for(auto &ref : ref_rx.globalMatch(kids_rx.match(pages).captured(1)))
		page_ids.push_back(ref.captured(1).toInt());

	//Qt writes all pages as direct children of the root node, nested page trees are not supported
	if(page_ids.empty() || static_cast<int>(page_ids.size()) != count_rx.match(pages).captured(1).toInt())
		return false;

	std::map<int, QByteArray> objects;
	int outlines_id = next_id++, first_id = 0, last_id = 0, count = 0;

	createItems(entries, outlines_id, page_ids, next_id, objects, first_id, last_id, count);

	objects[outlines_id] = QString("<<\n/Type /Outlines\n/First %1 0 R\n/Last %2 0 R\n/Count %3\n>>")
												 .arg(first_id).arg(last_id).arg(count).toLatin1();

	//The new version of the catalog references the outline and makes the readers display it
	catalog.chop(2);
	catalog += QString("/Outlines %1 0 R\n/PageMode /UseOutlines\n>>").arg(outlines_id);
	objects[catalog_id] = catalog.toLatin1();

	QByteArray update("\n");
	std::map<int, qint64> new_offsets;

	for(auto &[obj_id, content] : objects)
	{
		new_offsets[obj_id] = file_size + update.size();
		update += QByteArray::number(obj_id) + " 0 obj\n" + content + "\nendobj\n";
	}

	qint64 new_xref_pos = file_size + update.size();
	update += "xref\n";

	//One subsection per object, each entry having exactly 20 bytes
	for(auto &[obj_id, offset] : new_offsets)
		update += QString("%1 1\n%2 00000 n \n").arg(obj_id).arg(offset, 10, 10, QChar('0')).toLatin1();

	update += QString("trailer\n<<\n/Size %1\n/Root %2 0 R\n%3\n%4\n/Prev %5\n>>\nstartxref\n%6\n%%EOF\n")
						.arg(next_id).arg(catalog_id)
						.arg(info_rx.match(trailer).captured(), id_rx.match(trailer).captured())
						.arg(xref_pos).arg(new_xref_pos).toLatin1();

	return device.seek(file_size) && device.write(update) == update.size();
}

QString PdfOutlineWriter::readDictionary(QIODevice &device, qint64 offset, int obj_id)
{
	QByteArray buffer, chunk;

	if(offset <= 0 || !device.seek(offset))
		return "";

	do
	{
		chunk = device.read(4096);
		buffer += chunk;
	}
	while(!chunk.isEmpty() && !buffer.contains("endobj"));

	QString object = QString::fromLatin1(buffer.left(buffer.indexOf("endobj")));
	qsizetype start = object.indexOf("<<"), end = object.lastIndexOf(">>");

	if(!object.startsWith(QString("%1 0 obj").arg(obj_id)) || start < 0 || end < start)
		return "";

	return object.mid(start, end - start + 2);
}

void PdfOutlineWriter::createItems(const std::vector<Entry> &entries, int parent_id, const std::vector<int> &page_ids,
																	 int &next_id, std::map<int, QByteArray> &objects, int &first_id, int &last_id, int &count)
{
	auto number = [](double value){
		return QString::number(value, 'f', 2);
	};

	//The ids of the siblings are reserved beforehand since each one references its neighbors
	first_id = next_id;
	last_id = first_id + static_cast<int>(entries.size()) - 1;
	next_id = last_id + 1;
	count = static_cast<int>(entries.size());

	int id = first_id;

	for(auto &entry : entries)
	{
		int page_id = page_ids[std::clamp(entry.page_idx, 0, static_cast<int>(page_ids.size()) - 1)];
		QString dest, item;

		if(entry.fit_area)
		{
			dest = QString("[%1 0 R /FitR %2 %3 %4 %5]")
						 .arg(page_id)
						 .arg(number(entry.left), number(entry.bottom), number(entry.right), number(entry.top));
		}
		else
		{
			dest = QString("[%1 0 R /XYZ %2 %3 null]")
						 .arg(page_id).arg(number(entry.left), number(entry.top));
		}

		item = QString("<<\n/Title %1\n/Parent %2 0 R\n/Dest %3\n")
					 .arg(toPdfString(entry.title)).arg(parent_id).arg(dest);

		if(id > first_id)
			item += QString("/Prev %1 0 R\n").arg(id - 1);

		if(id < last_id)
			item += QString("/Next %1 0 R\n").arg(id + 1);

		if(!entry.children.empty())
		{
			int child_first = 0, child_last = 0, child_count = 0;

			createItems(entry.children, id, page_ids, next_id, objects, child_first, child_last, child_count);

			//A positive count means that the item is displayed expanded
			item += QString("/First %1 0 R\n/Last %2 0 R\n/Count %3\n").arg(child_first).arg(child_last).arg(child_count);
			count += child_count;
		}

		objects[id++] = (item + ">>").toLatin1();
	}
}

QString PdfOutlineWriter::toPdfString(const QString &text)
{
	QString hex = "<FEFF";

	for(auto &chr : text)
		hex += QString("%1").arg(static_cast<ushort>(chr.unicode()), 4, 16, QChar('0')).toUpper();

	return hex + ">";
}
