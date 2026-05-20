#include "./TargetCode.h"
#include "../SemanticPart/Semantic.h"

namespace
{
struct ProcMeta
{
	int codeLabel = 0;
	int parentLabel = -1;
	int localLevel = 1;
	string name = "main";
	symbtable *locals = nullptr;
};

struct Segment
{
	bool isMain = false;
	int procLabel = 0;
	vector<CodeFile *> codes;
};

struct PendingActual
{
	CodeKind kind;
	ARG *actual = nullptr;
	int formalOff = 0;
};

class MIPSGenerator
{
public:
	explicit MIPSGenerator(CodeFile *code) : code_(code)
	{
		procs_[0] = ProcMeta{0, -1, 1, "main", scope[1]};
		CollectProcMeta(scope[1], 0);
		CollectVariableStorage(scope[1], 0);
		CollectSegments();
		CollectTempStorage();
	}

	void Generate(const string &outputPath)
	{
		ofstream out(outputPath);
		if (!out.is_open())
		{
			cout << "MIPS 输出文件打开失败: " << outputPath << endl;
			return;
		}

		EmitData(out);
		EmitText(out);
		out.close();
	}

private:
	CodeFile *code_;
	map<int, ProcMeta> procs_;
	vector<Segment> segments_;
	map<string, string> storageLabelByKey_;
	map<string, int> storageWordsByKey_;
	map<int, map<int, string> > procOffsetLabels_;
	map<int, map<int, string> > tempLabels_;
	set<string> pointerLabels_;
	vector<string> regPool_{"$t0", "$t1", "$t2", "$t3", "$t4", "$t5", "$t6", "$t7", "$t8", "$t9"};
	int nextReg_ = 0;

	static string Sanitize(const string &raw)
	{
		string result;
		for (char ch : raw)
		{
			if (isalnum(static_cast<unsigned char>(ch)) || ch == '_')
				result.push_back(ch);
			else
				result.push_back('_');
		}
		if (result.empty())
			return "anon";
		if (isdigit(static_cast<unsigned char>(result[0])))
			result = "n_" + result;
		return result;
	}

	static int WordCount(typeir *type)
	{
		if (type == nullptr || type->size <= 0)
			return 1;
		return type->size;
	}

	void CollectProcMeta(symbtable *head, int parentLabel)
	{
		for (symbtable *node = head; node != nullptr; node = node->next)
		{
			if (node->attrir.kind != 2)
				continue;

			int codeLabel = node->attrir.procattr.code;
			ProcMeta meta;
			meta.codeLabel = codeLabel;
			meta.parentLabel = parentLabel;
			meta.localLevel = node->attrir.varattr.level + 1;
			meta.name = node->idname;
			meta.locals = node->attrir.link;
			procs_[codeLabel] = meta;
			CollectProcMeta(node->attrir.link, codeLabel);
		}
	}

	void CollectVariableStorage(symbtable *head, int ownerLabel)
	{
		for (symbtable *node = head; node != nullptr; node = node->next)
		{
			if (node->attrir.kind == 1)
			{
				string key = VarKey(ownerLabel, node->idname, node->attrir.varattr.level, node->attrir.varattr.off);
				if (!storageLabelByKey_.count(key))
				{
					string label;
					if (ownerLabel == 0)
						label = "g_" + Sanitize(node->idname) + "_o" + to_string(node->attrir.varattr.off);
					else
						label = "p" + to_string(ownerLabel) + "_" + Sanitize(node->idname) + "_o" + to_string(node->attrir.varattr.off);
					storageLabelByKey_[key] = label;
					storageWordsByKey_[key] = WordCount(node->attrir.idtype);
				}
				procOffsetLabels_[ownerLabel][node->attrir.varattr.off] = storageLabelByKey_[key];
			}
			else if (node->attrir.kind == 2 && node->attrir.link != nullptr)
			{
				CollectVariableStorage(node->attrir.link, node->attrir.procattr.code);
			}
		}
	}

	static string VarKey(int ownerLabel, const string &name, int level, int off)
	{
		return to_string(ownerLabel) + "|" + name + "|" + to_string(level) + "|" + to_string(off);
	}

	static string TempKey(int procLabel, int off)
	{
		return "temp|" + to_string(procLabel) + "|" + to_string(off);
	}

	void CollectSegments()
	{
		Segment current;
		bool inSegment = false;

		for (CodeFile *node = code_; node != nullptr; node = node->next)
		{
			if (node->onecode == nullptr)
				continue;

			if (node->onecode->codekind == PENTRY || node->onecode->codekind == MENTRY)
			{
				if (inSegment && !current.codes.empty())
					segments_.push_back(current);
				current = Segment();
				current.isMain = node->onecode->codekind == MENTRY;
				current.procLabel = current.isMain ? 0 : node->onecode->arg1->value;
				inSegment = true;
			}

			if (inSegment)
				current.codes.push_back(node);

			if (inSegment && node->onecode->codekind == ENDPROC)
			{
				segments_.push_back(current);
				inSegment = false;
			}
		}

		if (inSegment && !current.codes.empty())
			segments_.push_back(current);
	}

	void CollectTempStorage()
	{
		for (const Segment &segment : segments_)
		{
			for (CodeFile *node : segment.codes)
			{
				if (node->onecode == nullptr)
					continue;

				CollectTempFromArg(segment.procLabel, node->onecode->arg1);
				CollectTempFromArg(segment.procLabel, node->onecode->arg2);
				CollectTempFromArg(segment.procLabel, node->onecode->arg3);

				if (node->onecode->codekind == AADD && node->onecode->arg3 != nullptr && node->onecode->arg3->form == AddrForm && node->onecode->arg3->Addr.dataLevel == -1)
				{
					string label = tempLabels_[segment.procLabel][node->onecode->arg3->Addr.dataOff];
					pointerLabels_.insert(label);
				}
			}
		}
	}

	void CollectTempFromArg(int procLabel, ARG *arg)
	{
		if (arg == nullptr || arg->form != AddrForm || arg->Addr.dataLevel != -1)
			return;

		if (!tempLabels_[procLabel].count(arg->Addr.dataOff))
		{
			string prefix = procLabel == 0 ? "main" : "p" + to_string(procLabel);
			tempLabels_[procLabel][arg->Addr.dataOff] = prefix + "_temp_" + to_string(arg->Addr.dataOff);
			storageLabelByKey_[TempKey(procLabel, arg->Addr.dataOff)] = tempLabels_[procLabel][arg->Addr.dataOff];
			storageWordsByKey_[TempKey(procLabel, arg->Addr.dataOff)] = 1;
		}
	}

	bool ScopeHasVariable(symbtable *head, const string &name, int off) const
	{
		for (symbtable *node = head; node != nullptr; node = node->next)
		{
			if (node->attrir.kind == 1 && node->idname == name && node->attrir.varattr.off == off)
				return true;
		}
		return false;
	}

	int FindOwnerLabel(int currentProcLabel, const ARG *arg) const
	{
		if (arg == nullptr || arg->form != AddrForm)
			return 0;
		if (arg->Addr.dataLevel <= 1)
			return 0;

		int procLabel = currentProcLabel;
		while (procLabel != -1)
		{
			map<int, ProcMeta>::const_iterator it = procs_.find(procLabel);
			if (it != procs_.end())
			{
				const ProcMeta &meta = it->second;
				if (meta.localLevel == arg->Addr.dataLevel && ScopeHasVariable(meta.locals, arg->Addr.name, arg->Addr.dataOff))
					return procLabel;
				procLabel = meta.parentLabel;
			}
			else
			{
				break;
			}
		}

		for (map<int, ProcMeta>::const_iterator it = procs_.begin(); it != procs_.end(); ++it)
		{
			if (it->first == 0)
				continue;
			if (it->second.localLevel == arg->Addr.dataLevel && ScopeHasVariable(it->second.locals, arg->Addr.name, arg->Addr.dataOff))
				return it->first;
		}
		return 0;
	}

	string ResolveAddrLabel(const ARG *arg, int currentProcLabel) const
	{
		if (arg == nullptr || arg->form != AddrForm)
			return "";

		if (arg->Addr.dataLevel == -1)
		{
			map<int, map<int, string> >::const_iterator procIt = tempLabels_.find(currentProcLabel);
			if (procIt == tempLabels_.end())
				return "";
			map<int, string>::const_iterator tempIt = procIt->second.find(arg->Addr.dataOff);
			return tempIt == procIt->second.end() ? "" : tempIt->second;
		}

		int ownerLabel = FindOwnerLabel(currentProcLabel, arg);
		string key = VarKey(ownerLabel, arg->Addr.name, arg->Addr.dataLevel, arg->Addr.dataOff);
		map<string, string>::const_iterator it = storageLabelByKey_.find(key);
		if (it != storageLabelByKey_.end())
			return it->second;
		return "";
	}

	bool IsPointerLabel(const string &label) const
	{
		return pointerLabels_.count(label) != 0;
	}

	void EmitData(ofstream &out)
	{
		out << ".data\n";
		out << "newline_str: .asciiz \"\\n\"\n";

		vector<pair<string, int> > storage;
		for (map<string, string>::const_iterator it = storageLabelByKey_.begin(); it != storageLabelByKey_.end(); ++it)
		{
			storage.push_back(make_pair(it->second, storageWordsByKey_[it->first]));
		}

		sort(storage.begin(), storage.end());
		storage.erase(unique(storage.begin(), storage.end()), storage.end());
		for (const pair<string, int> &item : storage)
		{
			if (item.second <= 1)
				out << item.first << ": .word 0\n";
			else
				out << item.first << ": .space " << item.second * 4 << "\n";
		}
		out << "\n";
	}

	void EmitText(ofstream &out)
	{
		out << ".text\n";
		out << ".globl main\n\n";
		out << "entry:\n";
		out << "    j main\n\n";

		for (const Segment &segment : segments_)
			if (segment.isMain)
				EmitSegment(out, segment);
		for (const Segment &segment : segments_)
			if (!segment.isMain)
				EmitSegment(out, segment);
	}

	void EmitSegment(ofstream &out, const Segment &segment)
	{
		ResetRegs();
		if (segment.isMain)
			out << "main:\n";
		else
			out << ProcLabel(segment.procLabel) << ":\n";

		vector<PendingActual> pendingActuals;
		for (CodeFile *node : segment.codes)
		{
			if (node->onecode == nullptr)
				continue;
			EmitCode(out, segment.procLabel, node->onecode, pendingActuals);
		}

		if (segment.isMain)
		{
			out << "    li $v0, 10\n";
			out << "    syscall\n";
		}
		out << "\n";
	}

	void EmitCode(ofstream &out, int currentProcLabel, MidCode *code, vector<PendingActual> &pendingActuals)
	{
		ResetRegs();
		switch (code->codekind)
		{
		case PENTRY:
		case MENTRY:
			break;
		case ENDPROC:
		case RETURNC:
			out << "    jr $ra\n";
			break;
		case LABEL:
		case WHILESTART:
		case ENDWHILE:
			if (code->arg1 != nullptr)
				out << BlockLabel(code->arg1->label) << ":\n";
			break;
		case JUMP:
			if (code->arg1 != nullptr)
				out << "    j " << BlockLabel(code->arg1->label) << "\n";
			break;
		case JUMP0:
		{
			string reg = LoadValue(out, code->arg1, currentProcLabel);
			out << "    beq " << reg << ", $zero, " << BlockLabel(code->arg2->label) << "\n";
			break;
		}
		case READC:
			out << "    li $v0, 5\n";
			out << "    syscall\n";
			StoreValue(out, code->arg1, "$v0", currentProcLabel);
			break;
		case WRITEC:
		{
			string reg = LoadValue(out, code->arg1, currentProcLabel);
			out << "    move $a0, " << reg << "\n";
			out << "    li $v0, 1\n";
			out << "    syscall\n";
			out << "    la $a0, newline_str\n";
			out << "    li $v0, 4\n";
			out << "    syscall\n";
			break;
		}
		case ASSIG:
		{
			string src = LoadValue(out, code->arg2, currentProcLabel);
			StoreValue(out, code->arg1, src, currentProcLabel);
			break;
		}
		case ADD:
		case SUB:
		case MULT:
		case DIV:
		case EQC:
		case LTC:
			EmitArithmetic(out, currentProcLabel, code);
			break;
		case AADD:
			EmitAddressAdd(out, currentProcLabel, code);
			break;
		case VALACT:
		case VARACT:
			pendingActuals.push_back(PendingActual{code->codekind, code->arg1, code->arg2 == nullptr ? 0 : code->arg2->value});
			break;
		case CALL:
			EmitCall(out, currentProcLabel, code, pendingActuals);
			break;
		default:
			out << "    # unsupported midcode kind " << code->codekind << "\n";
			break;
		}
	}

	void EmitArithmetic(ofstream &out, int currentProcLabel, MidCode *code)
	{
		string left = LoadValue(out, code->arg1, currentProcLabel);
		string right = LoadValue(out, code->arg2, currentProcLabel);
		string result = AcquireReg();

		switch (code->codekind)
		{
		case ADD:
			out << "    addu " << result << ", " << left << ", " << right << "\n";
			break;
		case SUB:
			out << "    subu " << result << ", " << left << ", " << right << "\n";
			break;
		case MULT:
			out << "    mul " << result << ", " << left << ", " << right << "\n";
			break;
		case DIV:
			out << "    div " << left << ", " << right << "\n";
			out << "    mflo " << result << "\n";
			break;
		case EQC:
			out << "    seq " << result << ", " << left << ", " << right << "\n";
			break;
		case LTC:
			out << "    slt " << result << ", " << left << ", " << right << "\n";
			break;
		default:
			break;
		}

		StoreRaw(out, code->arg3, result, currentProcLabel);
	}

	void EmitAddressAdd(ofstream &out, int currentProcLabel, MidCode *code)
	{
		string base = LoadAddress(out, code->arg1, currentProcLabel);
		string off = LoadValue(out, code->arg2, currentProcLabel);
		string bytes = AcquireReg();
		string result = AcquireReg();

		out << "    sll " << bytes << ", " << off << ", 2\n";
		out << "    addu " << result << ", " << base << ", " << bytes << "\n";
		StoreRaw(out, code->arg3, result, currentProcLabel);
	}

	void EmitCall(ofstream &out, int currentProcLabel, MidCode *code, vector<PendingActual> &pendingActuals)
	{
		int calleeLabel = code->arg1 == nullptr ? 0 : code->arg1->label;
		for (const PendingActual &pending : pendingActuals)
		{
			map<int, map<int, string> >::const_iterator procIt = procOffsetLabels_.find(calleeLabel);
			if (procIt == procOffsetLabels_.end())
				continue;
			map<int, string>::const_iterator offIt = procIt->second.find(pending.formalOff);
			if (offIt == procIt->second.end())
				continue;

			if (pending.kind == VARACT)
			{
				string addrReg = LoadAddress(out, pending.actual, currentProcLabel);
				out << "    sw " << addrReg << ", " << offIt->second << "\n";
			}
			else
			{
				string valueReg = LoadValue(out, pending.actual, currentProcLabel);
				out << "    sw " << valueReg << ", " << offIt->second << "\n";
			}
		}
		pendingActuals.clear();
		out << "    jal " << ProcLabel(calleeLabel) << "\n";
	}

	string LoadValue(ofstream &out, ARG *arg, int currentProcLabel)
	{
		string reg = AcquireReg();
		if (arg == nullptr)
		{
			out << "    move " << reg << ", $zero\n";
			return reg;
		}

		if (arg->form == ValueForm)
		{
			out << "    li " << reg << ", " << arg->value << "\n";
			return reg;
		}

		if (arg->form == LabelForm)
		{
			out << "    li " << reg << ", " << arg->label << "\n";
			return reg;
		}

		string label = ResolveAddrLabel(arg, currentProcLabel);
		if (!label.empty())
		{
			if (IsPointerLabel(label))
			{
				string addrReg = AcquireReg();
				out << "    lw " << addrReg << ", " << label << "\n";
				out << "    lw " << reg << ", 0(" << addrReg << ")\n";
			}
			else
			{
				out << "    lw " << reg << ", " << label << "\n";
			}
			return reg;
		}

		out << "    li " << reg << ", " << arg->Addr.dataOff << "\n";
		return reg;
	}

	string LoadAddress(ofstream &out, ARG *arg, int currentProcLabel)
	{
		string reg = AcquireReg();
		if (arg == nullptr)
		{
			out << "    move " << reg << ", $zero\n";
			return reg;
		}

		if (arg->form == ValueForm)
		{
			out << "    li " << reg << ", " << arg->value << "\n";
			return reg;
		}

		if (arg->form == LabelForm)
		{
			out << "    li " << reg << ", " << arg->label << "\n";
			return reg;
		}

		string label = ResolveAddrLabel(arg, currentProcLabel);
		if (!label.empty())
		{
			if (IsPointerLabel(label))
				out << "    lw " << reg << ", " << label << "\n";
			else
				out << "    la " << reg << ", " << label << "\n";
			return reg;
		}

		out << "    li " << reg << ", " << arg->Addr.dataOff << "\n";
		return reg;
	}

	void StoreValue(ofstream &out, ARG *target, const string &valueReg, int currentProcLabel)
	{
		if (target == nullptr || target->form != AddrForm)
			return;

		string label = ResolveAddrLabel(target, currentProcLabel);
		if (!label.empty())
		{
			if (IsPointerLabel(label))
			{
				string addrReg = AcquireReg();
				out << "    lw " << addrReg << ", " << label << "\n";
				out << "    sw " << valueReg << ", 0(" << addrReg << ")\n";
			}
			else
			{
				out << "    sw " << valueReg << ", " << label << "\n";
			}
		}
	}

	void StoreRaw(ofstream &out, ARG *target, const string &valueReg, int currentProcLabel)
	{
		if (target == nullptr || target->form != AddrForm)
			return;

		string label = ResolveAddrLabel(target, currentProcLabel);
		if (!label.empty())
			out << "    sw " << valueReg << ", " << label << "\n";
	}

	string AcquireReg()
	{
		if (nextReg_ >= static_cast<int>(regPool_.size()))
			return "$t9";
		return regPool_[nextReg_++];
	}

	void ResetRegs()
	{
		nextReg_ = 0;
	}

	static string ProcLabel(int label)
	{
		return "proc_" + to_string(label);
	}

	static string BlockLabel(int label)
	{
		return "label_" + to_string(label);
	}
};
} // namespace

void GenerateMIPS(CodeFile *code, const string &outputPath)
{
	MIPSGenerator generator(code);
	generator.Generate(outputPath);
}
