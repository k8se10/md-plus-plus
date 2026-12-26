#include "languages.h"

#include <SciLexer.h>

#include <algorithm>
#include <map>

namespace mdpp::editor {
namespace {

// --- Words ----------------------------------------------------------------

constexpr const char k_ada[] =
    "abort abs abstract accept access aliased all and array at begin body case constant declare delay delta digits do else elsif end "
    "entry exception exit for function generic goto if in interface is limited loop mod new not null of or others out overriding "
    "package pragma private procedure protected raise range record rem renames requeue return reverse select separate some subtype "
    "synchronized tagged task terminate then type until use when while with xor";
constexpr const char k_asm[] =
    "aaa add addsd addss and bsf bsr bswap bt call cbw cdq clc cld cli cmp cmpxchg cpuid cqo cwd cwde dec div enter hlt idiv imul in "
    "inc int iret ja jae jb jbe jc je jecxz jg jge jl jle jmp jnb jnc jne jno jnp jns jnz jo jp jrcxz js jz lea leave lock lodsb loop "
    "mov movaps movd movdqa movdqu movq movsb movsd movss movsx movsxd movups movzx mul mulsd mulss neg nop not or out pop popa popf "
    "push pusha pushf pxor rdtsc rep repe repne ret rol ror sar sbb scasb seta setb sete setg setl setne setz shl shr stc std sti stosb "
    "stosd stosq sub subsd subss syscall sysenter test ud2 xadd xchg xor xorps";
constexpr const char k_asmreg[] =
    "al ah ax eax rax bl bh bx ebx rbx cl ch cx ecx rcx dl dh dx edx rdx si esi rsi sil di edi rdi dil bp ebp rbp sp esp rsp r8 r9 r10 "
    "r11 r12 r13 r14 r15 r8d r9d r10d r11d r12d r13d r14d r15d xmm0 xmm1 xmm2 xmm3 xmm4 xmm5 xmm6 xmm7 ymm0 ymm1 ymm2 ymm3 cs ds es fs "
    "gs ss rip eip";
constexpr const char k_asmdir[] =
    ".code .data .const .model .text align assume bits byte db dd default dq dw dword end endp ends equ extern extrn global include "
    "includelib invoke org proc proto ptr public qword resb resd resq resw section segment struct times word";
constexpr const char k_au3[] =
    "and byref case const continuecase continueloop default dim do else elseif endfunc endif endselect endswitch endwith enum exit "
    "exitloop false for func global if in local next not null or redim return select static step switch then to true until volatile "
    "wend while with";
constexpr const char k_batch[] =
    "assoc break call cd chcp chdir cls cmd color copy date del dir do echo else endlocal erase errorlevel exist exit for ftype goto if "
    "in md mkdir mklink move not nul off on path pause popd prompt pushd rd rem ren rename rmdir set setlocal shift start time title "
    "tree type ver verify vol equ neq lss leq gtr geq defined";
constexpr const char k_c[] =
    "auto break case const continue default do else enum extern for goto if inline register restrict return sizeof static struct switch "
    "typedef union volatile while _Alignas _Atomic _Generic _Noreturn _Static_assert _Thread_local alignas alignof bool constexpr false "
    "nullptr static_assert thread_local true typeof NULL";
constexpr const char k_ctypes[] =
    "char double float int long short signed unsigned void size_t ssize_t ptrdiff_t int8_t int16_t int32_t int64_t uint8_t uint16_t "
    "uint32_t uint64_t intptr_t uintptr_t wchar_t FILE";
constexpr const char k_cs[] =
    "abstract add as async await base break case catch checked class const continue default delegate do else enum event explicit extern "
    "false finally fixed for foreach get global goto if implicit in init interface internal is lock namespace new not null operator or "
    "and out override params partial private protected public readonly record ref remove required return sealed set sizeof stackalloc "
    "static struct switch this throw true try typeof unchecked unsafe using value var virtual volatile when where while with yield";
constexpr const char k_cstypes[] =
    "bool byte char decimal double dynamic float int long nint nuint object sbyte short string uint ulong ushort void Task List "
    "Dictionary Exception Console Guid DateTime";
constexpr const char k_cpp[] =
    "alignas alignof and asm auto break case catch class co_await co_return co_yield concept const const_cast consteval constexpr "
    "constinit continue decltype default delete do dynamic_cast else enum explicit export extern false final for friend goto if import "
    "inline module mutable namespace new noexcept not nullptr operator or override private protected public register reinterpret_cast "
    "requires return sizeof static static_assert static_cast struct switch template this thread_local throw true try typedef typeid "
    "typename union using virtual volatile while xor";
constexpr const char k_cpptypes[] =
    "bool char char8_t char16_t char32_t double float int long short signed unsigned void wchar_t size_t ptrdiff_t nullptr_t int8_t "
    "int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t intptr_t uintptr_t std string string_view wstring vector map set "
    "unordered_map unordered_set array optional variant tuple pair function unique_ptr shared_ptr weak_ptr span";
constexpr const char k_clojure[] =
    "and as-> binding case catch comment cond cond-> condp def defmacro defmethod defmulti defn defn- defonce defprotocol defrecord "
    "deftype do doseq dosync dotimes doto false finally fn for if if-let if-not import let letfn loop map ns new nil not or partial "
    "quote recur reduce reify require set! some-> str throw true try use var when when-let when-not while";
constexpr const char k_cmake[] =
    "add_compile_definitions add_compile_options add_custom_command add_custom_target add_dependencies add_executable add_library "
    "add_subdirectory add_test cmake_minimum_required cmake_policy configure_file enable_language enable_testing execute_process file "
    "find_library find_package find_path find_program get_filename_component get_property get_target_property include "
    "include_directories install link_directories link_libraries list mark_as_advanced message option project set set_property "
    "set_target_properties set_tests_properties source_group string target_compile_definitions target_compile_features "
    "target_compile_options target_include_directories target_link_libraries target_link_options target_sources unset return if elseif "
    "else endif foreach endforeach while endwhile function endfunction macro endmacro break continue";
constexpr const char k_cmakep[] =
    "ALIAS ALL AND APPEND ARCHIVE BUNDLE CACHE COMMAND COMMENT CONFIG CONFIGURE_DEPENDS CXX DEFINED DEPENDS DESTINATION DIRECTORY EQUAL "
    "EXCLUDE EXISTS FALSE FATAL_ERROR FILES FORCE GLOB GREATER IMPORTED INTERFACE INTERNAL LANGUAGES LESS LIBRARY MATCHES MODULE NAMES "
    "NOT OFF ON OPTIONAL OR OUTPUT PARENT_SCOPE PATH PRIVATE PROPERTIES PUBLIC QUIET REGEX REQUIRED RUNTIME SHARED STATIC STATUS "
    "STREQUAL STRING TARGET TARGETS TRUE VERSION WARNING WIN32 WORKING_DIRECTORY";
constexpr const char k_coffee[] =
    "and break by case catch class continue debugger delete do else extends false finally for if in instanceof is isnt loop new no not "
    "null of off on or return super switch then this throw true try typeof undefined unless until when while yes yield";
constexpr const char k_css[] =
    "align-content align-items align-self animation animation-delay animation-direction animation-duration animation-fill-mode "
    "animation-iteration-count animation-name animation-timing-function appearance aspect-ratio backdrop-filter background "
    "background-attachment background-clip background-color background-image background-origin background-position background-repeat "
    "background-size border border-bottom border-collapse border-color border-left border-radius border-right border-spacing "
    "border-style border-top border-width bottom box-shadow box-sizing caret-color clear clip-path color color-scheme column-count "
    "column-gap columns content cursor direction display fill filter flex flex-basis flex-direction flex-flow flex-grow flex-shrink "
    "flex-wrap float font font-family font-feature-settings font-size font-style font-variant font-weight gap grid grid-area "
    "grid-auto-flow grid-column grid-gap grid-row grid-template grid-template-areas grid-template-columns grid-template-rows height "
    "hyphens inset isolation justify-content justify-items justify-self left letter-spacing line-height list-style list-style-type "
    "margin margin-bottom margin-inline margin-left margin-right margin-top mask max-height max-width min-height min-width "
    "mix-blend-mode object-fit object-position opacity order outline outline-offset overflow overflow-wrap overflow-x overflow-y "
    "padding padding-bottom padding-inline padding-left padding-right padding-top perspective place-content place-items pointer-events "
    "position resize right rotate row-gap scale scroll-behavior stroke stroke-width tab-size table-layout text-align text-decoration "
    "text-indent text-overflow text-shadow text-transform text-wrap top touch-action transform transform-origin transition "
    "transition-delay transition-duration transition-property translate user-select vertical-align visibility white-space width "
    "will-change word-break word-spacing writing-mode z-index";
constexpr const char k_cssp[] =
    "active any-link checked default disabled empty enabled first-child first-of-type focus focus-visible focus-within fullscreen has "
    "hover in-range indeterminate invalid is lang last-child last-of-type link not nth-child nth-last-child nth-of-type only-child "
    "optional placeholder-shown read-only required root target valid visited where after before first-letter first-line marker "
    "placeholder selection backdrop";
constexpr const char k_d[] =
    "abstract alias align asm assert auto body break case cast catch class const continue debug default delegate delete deprecated do "
    "else enum export extern false final finally for foreach foreach_reverse function goto if immutable import in inout interface "
    "invariant is lazy macro mixin module new nothrow null out override package pragma private protected public pure ref return scope "
    "shared static struct super switch synchronized template this throw true try typeid typeof union unittest version while with";
constexpr const char k_dtypes[] =
    "bool byte cdouble char creal dchar double float int long real short string ubyte uint ulong ushort void wchar";
constexpr const char k_dart[] =
    "abstract as assert async await base break case catch class const continue covariant default deferred do else enum export extends "
    "extension external factory false final finally for get hide if implements import in interface is late library mixin new null of on "
    "operator part required rethrow return sealed set show static super switch sync this throw true try typedef var when while with "
    "yield";
constexpr const char k_darttypes[] =
    "bool double dynamic int Function Future Iterable List Map Never Null num Object Set Stream String void Widget BuildContext";
constexpr const char k_docker[] =
    "add arg cmd copy entrypoint env expose from healthcheck label maintainer onbuild run shell stopsignal user volume workdir as";
constexpr const char k_erlang[] =
    "after and andalso band begin bnot bor bsl bsr bxor case catch cond div else end fun if let maybe not of or orelse receive rem try "
    "when xor";
constexpr const char k_fsharp[] =
    "abstract and as assert base begin class default delegate do done downcast downto elif else end exception extern false finally "
    "fixed for fun function global if in inherit inline interface internal lazy let match member module mutable namespace new null of "
    "open or override private public rec return select static struct then to true try type upcast use val void when while with yield "
    "async";
constexpr const char k_fortran[] =
    "allocatable allocate assign associate block call case character class close common complex contains continue cycle data deallocate "
    "default dimension do double else elseif elsewhere end enddo endif entry equivalence exit external file forall format function goto "
    "if implicit in inout inquire integer intent interface intrinsic kind len logical module namelist none nullify only open optional "
    "out parameter pointer precision print private procedure program public pure read real recursive result return save select stop "
    "subroutine target then to type use where while write";
constexpr const char k_gd[] =
    "and as assert await break breakpoint class class_name const continue elif else enum extends false for func if in is match not null "
    "or pass preload return self setget signal static super true var void when while yield";
constexpr const char k_go[] =
    "break case chan const continue default defer else fallthrough false for func go goto if import interface iota map nil package "
    "range return select struct switch true type var";
constexpr const char k_gotypes[] =
    "any bool byte comparable complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint uint8 uint16 "
    "uint32 uint64 uintptr append cap clear close copy delete len make max min new panic print println recover";
constexpr const char k_haskell[] =
    "case class data default deriving do else family forall foreign if import in infix infixl infixr instance let mdo module newtype of "
    "proc rec then type where";
constexpr const char k_glsl[] =
    "attribute break buffer case centroid coherent const continue default discard do else false flat for highp if in inout invariant "
    "layout lowp mediump noperspective out patch precise precision readonly restrict return sample shared smooth struct subroutine "
    "switch true uniform varying volatile while writeonly cbuffer register packoffset groupshared numthreads technique pass";
constexpr const char k_glsltypes[] =
    "bool double dvec2 dvec3 dvec4 float int isampler2D ivec2 ivec3 ivec4 mat2 mat3 mat4 sampler1D sampler2D sampler2DArray sampler3D "
    "samplerCube uint uvec2 uvec3 uvec4 vec2 vec3 vec4 void float2 float3 float4 float3x3 float4x4 half half2 half3 half4 int2 int3 "
    "int4 uint2 uint3 uint4 Texture2D TextureCube SamplerState RWTexture2D StructuredBuffer";
constexpr const char k_inno[] =
    "Setup Types Components Tasks Dirs Files Icons INI InstallDelete Languages Messages CustomMessages LangOptions Registry Run "
    "UninstallDelete UninstallRun Code";
constexpr const char k_java[] =
    "abstract assert break case catch class const continue default do else enum exports extends false final finally for goto if "
    "implements import instanceof interface module native new non-sealed null package permits private protected public record requires "
    "return sealed static strictfp super switch synchronized this throw throws transient true try var volatile while yield";
constexpr const char k_javatypes[] =
    "boolean byte char double float int long short void String Object Integer Long Double Boolean Character List Map Set ArrayList "
    "HashMap Optional Exception";
constexpr const char k_js[] =
    "async await break case catch class const continue debugger default delete do else export extends false finally for from function "
    "get if import in instanceof let new null of return set static super switch this throw true try typeof undefined var void while "
    "with yield";
constexpr const char k_jstypes[] =
    "Array BigInt Boolean Date Error Function Infinity JSON Map Math NaN Number Object Promise Proxy Reflect RegExp Set String Symbol "
    "WeakMap WeakSet console document globalThis window";
constexpr const char k_julia[] =
    "abstract baremodule begin break catch const continue do else elseif end export false finally for function global if import in isa "
    "let local macro module mutable primitive quote return struct true try type using where while nothing missing";
constexpr const char k_kotlin[] =
    "abstract actual as break by catch class companion const constructor continue crossinline data do else enum expect external false "
    "final finally for fun get if import in infix init inline inner interface internal is lateinit noinline null object open operator "
    "out override package private protected public reified return sealed set super suspend tailrec this throw true try typealias typeof "
    "val var vararg when where while";
constexpr const char k_kotlintypes[] =
    "Any Boolean Byte Char Double Float Int List Long Map MutableList MutableMap Nothing Set Short String Unit";
constexpr const char k_lisp[] =
    "and assert begin block case ccase cond cons car cdr declaim declare decf defclass defconstant defgeneric define define-syntax "
    "defmacro defmethod defpackage defparameter defstruct defun defvar do dolist dotimes else error eval flet format funcall gensym go "
    "if in-package incf labels lambda let let* letrec list loop macrolet mapcar multiple-value-bind nil not or progn quote require "
    "return return-from set! setf setq t throw unless unwind-protect use when with-open-file";
constexpr const char k_lua[] =
    "and break do else elseif end false for function goto if in local nil not or repeat return then true until while";
constexpr const char k_luafn[] =
    "assert collectgarbage dofile error getmetatable ipairs load loadfile next pairs pcall print rawequal rawget rawlen rawset require "
    "select setmetatable tonumber tostring type warn xpcall _G _VERSION self coroutine debug io math os package string table utf8 game "
    "workspace script task wait spawn Instance Vector3 CFrame Color3 UDim2 Enum";
constexpr const char k_matlab[] =
    "break case catch classdef continue else elseif end endfunction endif endfor endwhile events for function global if methods "
    "otherwise parfor persistent properties return spmd switch try unwind_protect until while do";
constexpr const char k_nim[] =
    "addr and as asm bind block break case cast concept const continue converter defer discard distinct div do elif else end enum "
    "except export false finally for from func if import in include interface is isnot iterator let macro method mixin mod nil not "
    "notin object of or out proc ptr raise ref return shl shr static template true try tuple type using var when while xor yield int "
    "float string bool char seq array";
constexpr const char k_nsis[] =
    "Section SectionEnd Function FunctionEnd Name OutFile InstallDir RequestExecutionLevel Page File SetOutPath WriteRegStr "
    "WriteUninstaller Delete RMDir CreateShortcut CreateDirectory ExecWait Exec MessageBox StrCpy StrCmp Goto Return Abort Call Push "
    "Pop";
constexpr const char k_ocaml[] =
    "and as assert asr begin class constraint do done downto else end exception external false for fun function functor if in include "
    "inherit initializer land lazy let lor lsl lsr lxor match method mod module mutable new nonrec object of open or private rec sig "
    "struct then to true try type val virtual when while with";
constexpr const char k_pascal[] =
    "absolute abstract and array as asm assembler begin case class const constructor destructor dispinterface div do downto dynamic "
    "else end except exports external file finalization finally for forward function goto if implementation in inherited initialization "
    "inline interface is label library mod nil not object of on operator or out overload override packed private procedure program "
    "property protected public published raise read record reintroduce repeat resourcestring set shl shr static string then threadvar "
    "to try type unit until uses var virtual while with write xor boolean byte char double integer longint real single word true false";
constexpr const char k_perl[] =
    "and cmp continue do else elsif eq for foreach ge goto gt if last le local lt my ne next no not or our package redo require return "
    "state sub unless until use when while x xor BEGIN END bless chomp chop chr close defined delete die each exists grep join keys "
    "length map open ord pop print printf push ref reverse say scalar shift sort splice split sprintf substr uc lc undef unshift values "
    "warn wantarray";
constexpr const char k_php[] =
    "abstract and array as break callable case catch class clone const continue declare default do echo else elseif empty enddeclare "
    "endfor endforeach endif endswitch endwhile enum extends false final finally fn for foreach function global goto if implements "
    "include include_once instanceof insteadof interface isset list match namespace new null or print private protected public readonly "
    "require require_once return self static switch throw trait true try unset use var while xor yield bool int float string void mixed "
    "iterable object never parent count strlen";
constexpr const char k_ps[] =
    "begin break catch class configuration continue data define do dynamicparam else elseif end enum exit filter finally for foreach "
    "from function hidden if in inlinescript param parallel process return sequence static switch throw trap try until using var while "
    "workflow";
constexpr const char k_pscmd[] =
    "add-content add-member add-type clear-content clear-host compare-object convertfrom-json convertto-json copy-item export-csv "
    "foreach-object format-list format-table get-childitem get-command get-content get-credential get-date get-help get-item "
    "get-itemproperty get-location get-member get-process get-service import-csv import-module invoke-command invoke-expression "
    "invoke-restmethod invoke-webrequest join-path measure-object move-item new-item new-itemproperty new-object out-file out-null "
    "read-host remove-item rename-item resolve-path select-object select-string set-content set-executionpolicy set-item "
    "set-itemproperty set-location sort-object split-path start-process start-sleep stop-process test-connection test-path where-object "
    "write-error write-host write-output write-verbose write-warning";
constexpr const char k_python[] =
    "False None True and as assert async await break case class continue def del elif else except finally for from global if import in "
    "is lambda match nonlocal not or pass raise return try type while with yield";
constexpr const char k_pytypes[] =
    "abs all any bool bytes bytearray callable chr classmethod dict dir divmod enumerate eval exec filter float format frozenset "
    "getattr hasattr hash hex id input int isinstance issubclass iter len list map max min next object oct open ord pow print property "
    "range repr reversed round set setattr slice sorted staticmethod str sum super tuple type vars zip self cls Exception ValueError "
    "TypeError KeyError IndexError RuntimeError";
constexpr const char k_r[] =
    "if else repeat while function for in next break TRUE FALSE NULL Inf NaN NA NA_integer_ NA_real_ NA_character_";
constexpr const char k_rbase[] =
    "apply as.character as.numeric c cat cbind colnames data.frame dim factor head is.na lapply length library list matrix max mean "
    "median min names ncol nrow paste paste0 plot print quantile rbind read.csv rep require rnorm round sapply sd seq setwd sort source "
    "str subset sum summary table tail tapply unique var which write.csv";
constexpr const char k_ruby[] =
    "__FILE__ __LINE__ alias and begin BEGIN break case class def defined? do else elsif end END ensure false for if in module next nil "
    "not or redo rescue retry return self super then true undef unless until when while yield require require_relative attr_reader "
    "attr_writer attr_accessor include extend private public protected raise puts";
constexpr const char k_rust[] =
    "as async await break const continue crate dyn else enum extern false fn for if impl in let loop match mod move mut pub ref return "
    "self Self static struct super trait true type union unsafe use where while";
constexpr const char k_rusttypes[] =
    "bool char f32 f64 i8 i16 i32 i64 i128 isize str u8 u16 u32 u64 u128 usize";
constexpr const char k_ruststd[] =
    "Box Vec String Option Some None Result Ok Err Rc Arc Cell RefCell HashMap HashSet Iterator Clone Copy Debug Default Drop Eq Ord "
    "PartialEq PartialOrd Send Sync From Into";
constexpr const char k_scala[] =
    "abstract case catch class def do else enum export extends extension false final finally for given if implicit import inline lazy "
    "match new null object opaque open override package private protected return sealed super then this throw trait transparent true "
    "try type using val var while with yield";
constexpr const char k_scalatypes[] =
    "Any AnyRef Array Boolean Byte Char Double Either Float Future Int List Long Map Nothing Option Seq Set Short Some String Unit "
    "Vector None";
constexpr const char k_bash[] =
    "alias bg break builtin case cd command continue coproc declare dirname do done echo elif else esac eval exec exit export false fg "
    "fi for function getopts hash help if in jobs kill let local logout popd printf pushd pwd read readonly return select set shift "
    "shopt source suspend test then time times trap true type typeset ulimit umask unalias unset until wait while awk basename cat "
    "chmod chown cp curl cut date diff find git grep head install ln ls make mkdir mktemp mv rm rmdir sed sleep sort ssh sudo tail tar "
    "tee touch tr uname uniq wc wget which xargs";
constexpr const char k_sql[] =
    "add all alter and any as asc auto_increment autoincrement begin between by cascade case cast check collate column commit "
    "constraint create cross current_date current_time current_timestamp database declare default delete desc distinct drop else end "
    "escape except exec execute exists false fetch for foreign from full function grant group having if ilike in index inner insert "
    "intersect into is join key left like limit merge natural not null offset on or order outer over partition primary procedure "
    "recursive references replace returning revoke right rollback row rows select set table temporary then to top transaction trigger "
    "true truncate union unique update using values view when where while window with";
constexpr const char k_sqltypes[] =
    "bigint binary bit blob boolean char character clob date datetime datetime2 decimal double float int integer interval json jsonb "
    "money nchar numeric nvarchar real serial smallint text time timestamp timestamptz tinyint uuid varbinary varchar avg coalesce "
    "concat count dense_rank length lower max min now nullif rank round row_number substring sum trim upper";
constexpr const char k_swift[] =
    "actor any as associatedtype async await break case catch class continue convenience default defer deinit do dynamic else enum "
    "extension fallthrough false fileprivate final for func get guard if import in indirect infix init inout internal is isolated lazy "
    "let mutating nil nonisolated nonmutating open operator optional override postfix precedencegroup prefix private protocol public "
    "repeat required rethrows return self Self set some static struct subscript super switch throw throws true try typealias unowned "
    "var weak where while willSet didSet";
constexpr const char k_swifttypes[] =
    "Any AnyObject Array Bool Character Dictionary Double Error Float Int Int8 Int16 Int32 Int64 Optional Result Set String UInt UInt8 "
    "UInt16 UInt32 UInt64 URL Void";
constexpr const char k_tcl[] =
    "after append array break case catch cd clock close concat continue dict else elseif eof error eval exec exit expr fblocked "
    "fconfigure file flush for foreach format gets glob global history if incr info interp join lappend lindex linsert list llength "
    "load lrange lreplace lsearch lset lsort namespace open package pid proc puts pwd read regexp regsub rename return scan seek set "
    "socket source split string subst switch tell time trace unset update uplevel upvar variable vwait while";
constexpr const char k_ts[] =
    "abstract any as asserts async await break case catch class const constructor continue debugger declare default delete do else enum "
    "export extends false finally for from function get if implements import in infer instanceof interface is keyof let module "
    "namespace new null of override private protected public readonly require return satisfies set static super switch this throw true "
    "try type typeof undefined unique var void while with yield";
constexpr const char k_tstypes[] =
    "bigint boolean never number object string symbol unknown Array Date Error Function Map Math Number Object Partial Pick Omit "
    "Promise Readonly Record RegExp Set String console document window";
constexpr const char k_verilog[] =
    "always always_comb always_ff always_latch and assert assign automatic begin buf case casex casez class default defparam disable "
    "edge else end endcase endclass endfunction endgenerate endinterface endmodule endpackage endtask enum event for force forever fork "
    "function generate genvar if import initial inout input integer interface join localparam logic modport module nand negedge nor not "
    "or output package parameter posedge real reg release repeat return signed struct supply0 supply1 task time tri typedef union "
    "unique unsigned var virtual wait wand while wire wor xnor xor bit byte int";
constexpr const char k_vhdl[] =
    "access after alias all architecture array assert attribute begin block body buffer bus case component configuration constant "
    "disconnect downto else elsif end entity exit file for function generate generic group guarded if impure in inertial inout is label "
    "library linkage literal loop map new next null of on open others out package port postponed procedure process pure range record "
    "register reject report return select severity shared signal subtype then to transport type unaffected units until use variable "
    "wait when while with";
constexpr const char k_vb[] =
    "addhandler addressof alias and andalso as async await byref byval call case catch class const continue declare default delegate "
    "dim directcast do each else elseif end enum erase error event exit false finally for friend function get gettype global gosub goto "
    "handles if implements imports in inherits interface is isnot let lib like loop me mod module mustinherit mustoverride mybase "
    "myclass namespace new next not nothing notinheritable notoverridable of on operator option optional or orelse overloads "
    "overridable overrides paramarray partial preserve private property protected public raiseevent readonly redim rem removehandler "
    "resume return select set shadows shared static step stop structure sub synclock then throw to true try trycast typeof until using "
    "wend when while with withevents writeonly xor boolean byte char date decimal double integer long object sbyte short single string "
    "uinteger ulong ushort variant";
constexpr const char k_zig[] =
    "addrspace align allowzero and anyframe anytype asm async await break callconv catch comptime const continue defer else enum "
    "errdefer error export extern false fn for if inline linksection noalias noinline nosuspend null opaque or orelse packed pub resume "
    "return struct suspend switch test threadlocal true try undefined union unreachable usingnamespace var volatile while";
constexpr const char k_zigtypes[] =
    "anyerror anyopaque bool c_char c_int c_long c_uint comptime_float comptime_int f16 f32 f64 f128 i8 i16 i32 i64 i128 isize noreturn "
    "type u8 u16 u32 u64 u128 usize void";

// --- The languages --------------------------------------------------------

using Settings = std::vector<std::pair<std::string, std::string>>;

std::vector<Language> BuiltIn() {
    const Settings plainCpp = {{"lexer.cpp.track.preprocessor", "0"}}; // Code between #if and #endif is never dimmed: we don't know what is defined.
    return {
        {"Ada", " ada ", "ada", "*.ada;*.adb;*.ads", "--", "", "", {k_ada}, {}},
        {"Assembly", " asm nasm masm ", "asm", "*.asm;*.s;*.nasm;*.inc", ";", "", "", {k_asm, "", k_asmreg, k_asmdir}, {}},
        {"AutoIt", " au3 autoit ", "au3", "*.au3", ";", "#cs", "#ce", {k_au3}, {}},
        {"Batch", " bat batch cmd ", "batch", "*.bat;*.cmd", "rem ", "", "", {k_batch}, {}},
        {"C", " c ", "cpp", "*.c", "//", "/*", "*/", {k_c, k_ctypes}, plainCpp},
        {"C#", " cs csharp c# ", "cpp", "*.cs;*.csx", "//", "/*", "*/", {k_cs, k_cstypes}, plainCpp},
        {"C++", " cpp c++ cc cxx ", "cpp", "*.cpp;*.cc;*.cxx;*.c++;*.h;*.hh;*.hpp;*.hxx;*.inl;*.ipp;*.ino;*.cppm;*.ixx", "//", "/*", "*/", {k_cpp, k_cpptypes}, plainCpp},
        {"Clojure", " clojure clj ", "lisp", "*.clj;*.cljs;*.cljc;*.edn", ";;", "", "", {k_clojure}, {}},
        {"CMake", " cmake ", "cmake", "cmakelists.txt;*.cmake", "#", "", "", {k_cmake, k_cmakep}, {}},
        {"CoffeeScript", " coffee coffeescript ", "coffeescript", "*.coffee", "#", "###", "###", {k_coffee}, {}},
        {"CSS", " css scss less ", "css", "*.css;*.scss;*.less", "", "/*", "*/", {k_css, k_cssp}, {{"lexer.css.scss.language", "1"}}},
        {"D", " d ", "d", "*.d;*.di", "//", "/*", "*/", {k_d, k_dtypes}, {}},
        {"Dart", " dart ", "dart", "*.dart", "//", "/*", "*/", {k_dart, "", "", k_darttypes}, {}},
        {"Diff", " diff patch ", "diff", "*.diff;*.patch;*.rej", "", "", "", {}, {}},
        {"Dockerfile", " dockerfile docker ", "conf", "dockerfile;*.dockerfile;containerfile", "#", "", "", {k_docker}, {}},
        {"Erlang", " erlang erl ", "erlang", "*.erl;*.hrl", "%", "", "", {k_erlang}, {}},
        {"F#", " fsharp f# ", "fsharp", "*.fs;*.fsi;*.fsx", "//", "(*", "*)", {k_fsharp}, {}},
        {"Fortran", " fortran ", "fortran", "*.f90;*.f95;*.f03;*.f08;*.f;*.for", "!", "", "", {k_fortran}, {}},
        {"GDScript", " gdscript gd ", "gdscript", "*.gd", "#", "", "", {k_gd}, {}, true},
        {"Go", " go golang ", "cpp", "*.go", "//", "/*", "*/", {k_go, k_gotypes}, {{"lexer.cpp.backquoted.strings", "1"}, {"lexer.cpp.track.preprocessor", "0"}}},
        {"Haskell", " haskell hs ", "haskell", "*.hs;*.lhs", "--", "{-", "-}", {k_haskell}, {}},
        {"HLSL and GLSL", " hlsl glsl ", "cpp", "*.hlsl;*.hlsli;*.glsl;*.vert;*.frag;*.comp;*.geom;*.fx;*.shader", "//", "/*", "*/", {k_glsl, k_glsltypes}, plainCpp},
        {"INI", " ini conf config properties cfg ", "props", "*.ini;*.cfg;*.conf;*.properties;*.inf;*.url;*.desktop;*.editorconfig;.editorconfig;.gitconfig;.npmrc;*.env;.env;*.reg.ini", ";", "", "", {}, {}},
        {"Inno Setup", " inno iss ", "inno", "*.iss", ";", "", "", {k_inno}, {}},
        {"Java", " java ", "cpp", "*.java", "//", "/*", "*/", {k_java, k_javatypes}, {{"lexer.cpp.triplequoted.strings", "1"}, {"lexer.cpp.track.preprocessor", "0"}}},
        {"JavaScript", " js javascript node jsx mjs ", "cpp", "*.js;*.mjs;*.cjs;*.jsx", "//", "/*", "*/", {k_js, k_jstypes}, {{"lexer.cpp.backquoted.strings", "1"}, {"lexer.cpp.track.preprocessor", "0"}}},
        {"JSON", " json jsonc json5 ", "json", "*.json;*.jsonc;*.json5;*.webmanifest;*.ipynb;*.geojson;.prettierrc;.eslintrc", "//", "/*", "*/", {"true false null"}, {{"lexer.json.allow.comments", "1"}}},
        {"Julia", " julia jl ", "julia", "*.jl", "#", "#=", "=#", {k_julia}, {}},
        {"Kotlin", " kotlin kt ", "cpp", "*.kt;*.kts", "//", "/*", "*/", {k_kotlin, k_kotlintypes}, {{"lexer.cpp.triplequoted.strings", "1"}, {"lexer.cpp.track.preprocessor", "0"}}},
        {"LaTeX", " latex tex ", "latex", "*.tex;*.sty;*.cls;*.ltx", "%", "", "", {}, {}},
        {"Lisp", " lisp scheme elisp ", "lisp", "*.lisp;*.lsp;*.el;*.scm;*.ss;*.rkt;*.cl", ";;", "#|", "|#", {k_lisp}, {}},
        {"Lua", " lua luau ", "lua", "*.lua;*.luau", "--", "--[[", "]]", {k_lua, k_luafn}, {}},
        {"Makefile", " make makefile ", "makefile", "makefile;gnumakefile;*.mk;*.mak", "#", "", "", {}, {}},
        {"MATLAB", " matlab octave ", "matlab", "*.m;*.matlab", "%", "", "", {k_matlab}, {}},
        {"Nim", " nim ", "nim", "*.nim;*.nims;*.nimble", "#", "", "", {k_nim}, {}, true},
        {"NSIS", " nsis ", "nsis", "*.nsi;*.nsh", ";", "/*", "*/", {k_nsis}, {}},
        {"OCaml", " ocaml ml ", "caml", "*.ml;*.mli", "", "(*", "*)", {k_ocaml}, {}},
        {"Pascal", " pascal delphi ", "pascal", "*.pas;*.pp;*.dpr;*.lpr", "//", "{", "}", {k_pascal}, {}},
        {"Perl", " perl pl ", "perl", "*.pl;*.pm;*.t", "#", "", "", {k_perl}, {}},
        {"PHP", " php ", "hypertext", "*.php;*.phtml;*.php5", "//", "/*", "*/", {"", "", "", "", k_php}, {}},
        {"PowerShell", " powershell ps1 pwsh ", "powershell", "*.ps1;*.psm1;*.psd1", "#", "<#", "#>", {k_ps, k_pscmd}, {}},
        {"Python", " python py python3 python2 ", "python", "*.py;*.pyw;*.pyi;*.gyp;sconstruct;wscript", "#", "", "", {k_python, k_pytypes}, {}, true},
        {"R", " r rscript ", "r", "*.r;*.rprofile", "#", "", "", {k_r, k_rbase}, {}},
        {"Registry file", " reg registry ", "registry", "*.reg", ";", "", "", {}, {}},
        {"Ruby", " ruby rb ", "ruby", "*.rb;*.rake;*.gemspec;rakefile;gemfile;*.ru", "#", "", "", {k_ruby}, {}},
        {"Rust", " rust rs ", "rust", "*.rs", "//", "/*", "*/", {k_rust, k_rusttypes, k_ruststd}, {}},
        {"Scala", " scala ", "cpp", "*.scala;*.sc;*.sbt", "//", "/*", "*/", {k_scala, k_scalatypes}, {{"lexer.cpp.triplequoted.strings", "1"}, {"lexer.cpp.track.preprocessor", "0"}}},
        {"Shell", " sh bash shell zsh ksh dash ", "bash", "*.sh;*.bash;*.zsh;*.ksh;.bashrc;.bash_profile;.profile;.zshrc;*.command;pkgbuild", "#", "", "", {k_bash}, {}},
        {"SQL", " sql mysql ", "sql", "*.sql;*.ddl;*.dml", "--", "/*", "*/", {k_sql, k_sqltypes}, {}},
        {"Swift", " swift ", "cpp", "*.swift", "//", "/*", "*/", {k_swift, k_swifttypes}, {{"lexer.cpp.triplequoted.strings", "1"}, {"lexer.cpp.track.preprocessor", "0"}}},
        {"Tcl", " tcl ", "tcl", "*.tcl;*.tk", "#", "", "", {k_tcl}, {}},
        {"TOML", " toml ", "toml", "*.toml;cargo.lock;poetry.lock", "#", "", "", {"true false inf nan"}, {}},
        {"TypeScript", " ts typescript tsx ", "cpp", "*.ts;*.tsx;*.mts;*.cts", "//", "/*", "*/", {k_ts, k_tstypes}, {{"lexer.cpp.backquoted.strings", "1"}, {"lexer.cpp.track.preprocessor", "0"}}},
        {"Verilog", " verilog systemverilog ", "verilog", "*.v;*.sv;*.svh;*.vh", "//", "/*", "*/", {k_verilog}, {}},
        {"VHDL", " vhdl ", "vhdl", "*.vhd;*.vhdl", "--", "", "", {k_vhdl}, {}},
        {"Visual Basic", " vb vbs vba vbscript ", "vb", "*.vb;*.vbs;*.bas;*.frm", "'", "", "", {k_vb}, {}},
        {"XML data", " svg xsl xaml ", "xml", "*.svg;*.xsl;*.xslt;*.xsd;*.xaml;*.csproj;*.vcxproj;*.props;*.targets;*.plist;*.config;*.resx;*.manifest;*.rss;*.atom;*.kml;*.gpx;*.wsdl;*.nuspec;*.slnx", "", "<!--", "-->", {}, {}},
        {"YAML", " yaml yml ", "yaml", "*.yaml;*.yml;.clang-format;.clang-tidy;.clangd", "#", "", "", {"true false yes no null on off"}, {}, true},
        {"Zig", " zig zon ", "zig", "*.zig;*.zon", "//", "", "", {k_zig, "", "", k_zigtypes}, {}},
    };
}

std::vector<Language>& All() {
    static std::vector<Language> all = [] {
        std::vector<Language> languages = BuiltIn();
        languages.reserve(languages.size() + 200); // Pointers to them are kept.
        return languages;
    }();
    return all;
}

// --- What the lexers' styles mean -----------------------------------------

using Looks = std::vector<std::pair<int, Look>>;

const std::map<std::string, Looks, std::less<>>& LookTable() {
    using enum Look;
    static const std::map<std::string, Looks, std::less<>> table = {
        {"cpp", {{SCE_C_COMMENT, Comment}, {SCE_C_COMMENTLINE, Comment}, {SCE_C_COMMENTDOC, Comment}, {SCE_C_COMMENTLINEDOC, Comment}, {SCE_C_COMMENTDOCKEYWORD, Comment}, {SCE_C_COMMENTDOCKEYWORDERROR, Comment}, {SCE_C_PREPROCESSORCOMMENT, Comment}, {SCE_C_PREPROCESSORCOMMENTDOC, Comment}, {SCE_C_TASKMARKER, Comment}, {SCE_C_NUMBER, Number}, {SCE_C_WORD, Keyword}, {SCE_C_WORD2, Type}, {SCE_C_GLOBALCLASS, Type}, {SCE_C_STRING, String}, {SCE_C_CHARACTER, String}, {SCE_C_STRINGEOL, String}, {SCE_C_VERBATIM, String}, {SCE_C_STRINGRAW, String}, {SCE_C_TRIPLEVERBATIM, String}, {SCE_C_HASHQUOTEDSTRING, String}, {SCE_C_REGEX, String}, {SCE_C_ESCAPESEQUENCE, Number}, {SCE_C_UUID, Number}, {SCE_C_USERLITERAL, Number}, {SCE_C_PREPROCESSOR, Directive}}},
        {"python", {{SCE_P_COMMENTLINE, Comment}, {SCE_P_COMMENTBLOCK, Comment}, {SCE_P_NUMBER, Number}, {SCE_P_STRING, String}, {SCE_P_CHARACTER, String}, {SCE_P_TRIPLE, String}, {SCE_P_TRIPLEDOUBLE, String}, {SCE_P_STRINGEOL, String}, {SCE_P_FSTRING, String}, {SCE_P_FCHARACTER, String}, {SCE_P_FTRIPLE, String}, {SCE_P_FTRIPLEDOUBLE, String}, {SCE_P_WORD, Keyword}, {SCE_P_WORD2, Type}, {SCE_P_CLASSNAME, Name}, {SCE_P_DEFNAME, Name}, {SCE_P_DECORATOR, Directive}}},
        {"json", {{SCE_JSON_NUMBER, Number}, {SCE_JSON_STRING, String}, {SCE_JSON_STRINGEOL, Error}, {SCE_JSON_PROPERTYNAME, Tag}, {SCE_JSON_ESCAPESEQUENCE, Number}, {SCE_JSON_LINECOMMENT, Comment}, {SCE_JSON_BLOCKCOMMENT, Comment}, {SCE_JSON_URI, String}, {SCE_JSON_COMPACTIRI, String}, {SCE_JSON_KEYWORD, Number}, {SCE_JSON_LDKEYWORD, Keyword}, {SCE_JSON_ERROR, Error}}},
        {"yaml", {{SCE_YAML_COMMENT, Comment}, {SCE_YAML_IDENTIFIER, Tag}, {SCE_YAML_KEYWORD, Number}, {SCE_YAML_NUMBER, Number}, {SCE_YAML_REFERENCE, Variable}, {SCE_YAML_DOCUMENT, Directive}, {SCE_YAML_TEXT, String}, {SCE_YAML_ERROR, Error}}},
        {"toml", {{SCE_TOML_COMMENT, Comment}, {SCE_TOML_KEYWORD, Number}, {SCE_TOML_NUMBER, Number}, {SCE_TOML_TABLE, Name}, {SCE_TOML_KEY, Tag}, {SCE_TOML_ERROR, Error}, {SCE_TOML_STRING_SQ, String}, {SCE_TOML_STRING_DQ, String}, {SCE_TOML_TRIPLE_STRING_SQ, String}, {SCE_TOML_TRIPLE_STRING_DQ, String}, {SCE_TOML_ESCAPECHAR, Number}, {SCE_TOML_DATETIME, Number}, {SCE_TOML_STRINGEOL, String}}},
        {"props", {{SCE_PROPS_COMMENT, Comment}, {SCE_PROPS_SECTION, Name}, {SCE_PROPS_ASSIGNMENT, Keyword}, {SCE_PROPS_DEFVAL, Directive}, {SCE_PROPS_KEY, Tag}}},
        {"css", {{SCE_CSS_TAG, Tag}, {SCE_CSS_CLASS, Name}, {SCE_CSS_PSEUDOCLASS, Name}, {SCE_CSS_PSEUDOELEMENT, Name}, {SCE_CSS_EXTENDED_PSEUDOCLASS, Name}, {SCE_CSS_EXTENDED_PSEUDOELEMENT, Name}, {SCE_CSS_IDENTIFIER, Number}, {SCE_CSS_IDENTIFIER2, Number}, {SCE_CSS_IDENTIFIER3, Number}, {SCE_CSS_EXTENDED_IDENTIFIER, Number}, {SCE_CSS_UNKNOWN_IDENTIFIER, Number}, {SCE_CSS_COMMENT, Comment}, {SCE_CSS_ID, Name}, {SCE_CSS_IMPORTANT, Keyword}, {SCE_CSS_DIRECTIVE, Keyword}, {SCE_CSS_GROUP_RULE, Keyword}, {SCE_CSS_DOUBLESTRING, String}, {SCE_CSS_SINGLESTRING, String}, {SCE_CSS_ATTRIBUTE, Tag}, {SCE_CSS_VARIABLE, Variable}}},
        {"sql", {{SCE_SQL_COMMENT, Comment}, {SCE_SQL_COMMENTLINE, Comment}, {SCE_SQL_COMMENTDOC, Comment}, {SCE_SQL_COMMENTLINEDOC, Comment}, {SCE_SQL_COMMENTDOCKEYWORD, Comment}, {SCE_SQL_SQLPLUS_COMMENT, Comment}, {SCE_SQL_NUMBER, Number}, {SCE_SQL_WORD, Keyword}, {SCE_SQL_WORD2, Type}, {SCE_SQL_STRING, String}, {SCE_SQL_CHARACTER, String}, {SCE_SQL_QUOTEDIDENTIFIER, Variable}}},
        {"bash", {{SCE_SH_ERROR, Error}, {SCE_SH_COMMENTLINE, Comment}, {SCE_SH_NUMBER, Number}, {SCE_SH_WORD, Keyword}, {SCE_SH_STRING, String}, {SCE_SH_CHARACTER, String}, {SCE_SH_SCALAR, Variable}, {SCE_SH_PARAM, Variable}, {SCE_SH_BACKTICKS, String}, {SCE_SH_HERE_DELIM, Directive}, {SCE_SH_HERE_Q, String}}},
        {"batch", {{SCE_BAT_COMMENT, Comment}, {SCE_BAT_WORD, Keyword}, {SCE_BAT_LABEL, Name}, {SCE_BAT_HIDE, Directive}, {SCE_BAT_COMMAND, Type}, {SCE_BAT_IDENTIFIER, Variable}, {SCE_BAT_AFTER_LABEL, Comment}}},
        {"powershell", {{SCE_POWERSHELL_COMMENT, Comment}, {SCE_POWERSHELL_COMMENTSTREAM, Comment}, {SCE_POWERSHELL_COMMENTDOCKEYWORD, Comment}, {SCE_POWERSHELL_STRING, String}, {SCE_POWERSHELL_CHARACTER, String}, {SCE_POWERSHELL_HERE_STRING, String}, {SCE_POWERSHELL_HERE_CHARACTER, String}, {SCE_POWERSHELL_NUMBER, Number}, {SCE_POWERSHELL_VARIABLE, Variable}, {SCE_POWERSHELL_KEYWORD, Keyword}, {SCE_POWERSHELL_CMDLET, Name}, {SCE_POWERSHELL_ALIAS, Name}, {SCE_POWERSHELL_FUNCTION, Name}}},
        {"lua", {{SCE_LUA_COMMENT, Comment}, {SCE_LUA_COMMENTLINE, Comment}, {SCE_LUA_COMMENTDOC, Comment}, {SCE_LUA_NUMBER, Number}, {SCE_LUA_WORD, Keyword}, {SCE_LUA_WORD2, Type}, {SCE_LUA_STRING, String}, {SCE_LUA_CHARACTER, String}, {SCE_LUA_LITERALSTRING, String}, {SCE_LUA_STRINGEOL, String}, {SCE_LUA_PREPROCESSOR, Directive}, {SCE_LUA_LABEL, Name}}},
        {"ruby", {{SCE_RB_ERROR, Error}, {SCE_RB_COMMENTLINE, Comment}, {SCE_RB_POD, Comment}, {SCE_RB_NUMBER, Number}, {SCE_RB_WORD, Keyword}, {SCE_RB_WORD_DEMOTED, Keyword}, {SCE_RB_STRING, String}, {SCE_RB_CHARACTER, String}, {SCE_RB_CLASSNAME, Name}, {SCE_RB_DEFNAME, Name}, {SCE_RB_MODULE_NAME, Name}, {SCE_RB_REGEX, String}, {SCE_RB_GLOBAL, Variable}, {SCE_RB_SYMBOL, Number}, {SCE_RB_INSTANCE_VAR, Variable}, {SCE_RB_CLASS_VAR, Variable}, {SCE_RB_BACKTICKS, String}, {SCE_RB_HERE_DELIM, Directive}, {SCE_RB_HERE_Q, String}, {SCE_RB_HERE_QQ, String}, {SCE_RB_HERE_QX, String}, {SCE_RB_STRING_Q, String}, {SCE_RB_STRING_QQ, String}, {SCE_RB_STRING_QX, String}, {SCE_RB_STRING_QR, String}, {SCE_RB_STRING_QW, String}, {SCE_RB_STRING_W, String}, {SCE_RB_STRING_I, String}, {SCE_RB_STRING_QI, String}, {SCE_RB_STRING_QS, String}}},
        {"perl", {{SCE_PL_ERROR, Error}, {SCE_PL_COMMENTLINE, Comment}, {SCE_PL_POD, Comment}, {SCE_PL_POD_VERB, Comment}, {SCE_PL_NUMBER, Number}, {SCE_PL_WORD, Keyword}, {SCE_PL_STRING, String}, {SCE_PL_CHARACTER, String}, {SCE_PL_PREPROCESSOR, Directive}, {SCE_PL_SCALAR, Variable}, {SCE_PL_ARRAY, Variable}, {SCE_PL_HASH, Variable}, {SCE_PL_SYMBOLTABLE, Variable}, {SCE_PL_REGEX, String}, {SCE_PL_REGSUBST, String}, {SCE_PL_LONGQUOTE, String}, {SCE_PL_BACKTICKS, String}, {SCE_PL_HERE_DELIM, Directive}, {SCE_PL_HERE_Q, String}, {SCE_PL_HERE_QQ, String}, {SCE_PL_HERE_QX, String}, {SCE_PL_STRING_Q, String}, {SCE_PL_STRING_QQ, String}, {SCE_PL_STRING_QX, String}, {SCE_PL_STRING_QR, String}, {SCE_PL_STRING_QW, String}, {SCE_PL_STRING_VAR, Variable}, {SCE_PL_STRING_QQ_VAR, Variable}, {SCE_PL_HERE_QQ_VAR, Variable}, {SCE_PL_XLAT, String}}},
        {"rust", {{SCE_RUST_COMMENTBLOCK, Comment}, {SCE_RUST_COMMENTLINE, Comment}, {SCE_RUST_COMMENTBLOCKDOC, Comment}, {SCE_RUST_COMMENTLINEDOC, Comment}, {SCE_RUST_NUMBER, Number}, {SCE_RUST_WORD, Keyword}, {SCE_RUST_WORD2, Type}, {SCE_RUST_WORD3, Type}, {SCE_RUST_STRING, String}, {SCE_RUST_STRINGR, String}, {SCE_RUST_CHARACTER, String}, {SCE_RUST_BYTESTRING, String}, {SCE_RUST_BYTESTRINGR, String}, {SCE_RUST_BYTECHARACTER, String}, {SCE_RUST_CSTRING, String}, {SCE_RUST_CSTRINGR, String}, {SCE_RUST_LIFETIME, Variable}, {SCE_RUST_MACRO, Name}, {SCE_RUST_LEXERROR, Error}}},
        {"xml", {{SCE_H_TAG, Tag}, {SCE_H_TAGUNKNOWN, Tag}, {SCE_H_TAGEND, Tag}, {SCE_H_ATTRIBUTE, Type}, {SCE_H_ATTRIBUTEUNKNOWN, Type}, {SCE_H_NUMBER, Number}, {SCE_H_DOUBLESTRING, String}, {SCE_H_SINGLESTRING, String}, {SCE_H_COMMENT, Comment}, {SCE_H_XCCOMMENT, Comment}, {SCE_H_SGML_COMMENT, Comment}, {SCE_H_ENTITY, Number}, {SCE_H_XMLSTART, Directive}, {SCE_H_XMLEND, Directive}, {SCE_H_CDATA, String}, {SCE_H_QUESTION, Directive}, {SCE_H_VALUE, String}, {SCE_H_SGML_DEFAULT, Directive}, {SCE_H_SGML_COMMAND, Directive}, {SCE_H_SGML_DOUBLESTRING, String}, {SCE_H_SGML_SIMPLESTRING, String}}},
        {"makefile", {{SCE_MAKE_COMMENT, Comment}, {SCE_MAKE_PREPROCESSOR, Directive}, {SCE_MAKE_IDENTIFIER, Variable}, {SCE_MAKE_TARGET, Name}, {SCE_MAKE_IDEOL, Error}}},
        {"cmake", {{SCE_CMAKE_COMMENT, Comment}, {SCE_CMAKE_STRINGDQ, String}, {SCE_CMAKE_STRINGLQ, String}, {SCE_CMAKE_STRINGRQ, String}, {SCE_CMAKE_COMMANDS, Keyword}, {SCE_CMAKE_PARAMETERS, Type}, {SCE_CMAKE_VARIABLE, Variable}, {SCE_CMAKE_WHILEDEF, Keyword}, {SCE_CMAKE_FOREACHDEF, Keyword}, {SCE_CMAKE_IFDEFINEDEF, Keyword}, {SCE_CMAKE_MACRODEF, Keyword}, {SCE_CMAKE_STRINGVAR, Variable}, {SCE_CMAKE_NUMBER, Number}}},
        {"diff", {{SCE_DIFF_COMMENT, Comment}, {SCE_DIFF_COMMAND, Keyword}, {SCE_DIFF_HEADER, Name}, {SCE_DIFF_POSITION, Directive}, {SCE_DIFF_DELETED, Removed}, {SCE_DIFF_ADDED, Added}, {SCE_DIFF_CHANGED, Variable}, {SCE_DIFF_PATCH_ADD, Added}, {SCE_DIFF_PATCH_DELETE, Removed}, {SCE_DIFF_REMOVED_PATCH_ADD, Removed}, {SCE_DIFF_REMOVED_PATCH_DELETE, Added}}},
        {"r", {{SCE_R_COMMENT, Comment}, {SCE_R_KWORD, Keyword}, {SCE_R_BASEKWORD, Type}, {SCE_R_OTHERKWORD, Type}, {SCE_R_NUMBER, Number}, {SCE_R_STRING, String}, {SCE_R_STRING2, String}, {SCE_R_RAWSTRING, String}, {SCE_R_RAWSTRING2, String}, {SCE_R_BACKTICKS, Variable}, {SCE_R_ESCAPESEQUENCE, Number}, {SCE_R_INFIX, Keyword}}},
        {"vb", {{SCE_B_COMMENT, Comment}, {SCE_B_COMMENTBLOCK, Comment}, {SCE_B_DOCLINE, Comment}, {SCE_B_DOCBLOCK, Comment}, {SCE_B_NUMBER, Number}, {SCE_B_HEXNUMBER, Number}, {SCE_B_BINNUMBER, Number}, {SCE_B_DATE, Number}, {SCE_B_KEYWORD, Keyword}, {SCE_B_KEYWORD2, Type}, {SCE_B_STRING, String}, {SCE_B_STRINGEOL, String}, {SCE_B_PREPROCESSOR, Directive}, {SCE_B_ERROR, Error}}},
        {"pascal", {{SCE_PAS_COMMENT, Comment}, {SCE_PAS_COMMENT2, Comment}, {SCE_PAS_COMMENTLINE, Comment}, {SCE_PAS_PREPROCESSOR, Directive}, {SCE_PAS_PREPROCESSOR2, Directive}, {SCE_PAS_NUMBER, Number}, {SCE_PAS_HEXNUMBER, Number}, {SCE_PAS_WORD, Keyword}, {SCE_PAS_STRING, String}, {SCE_PAS_STRINGEOL, String}, {SCE_PAS_CHARACTER, String}, {SCE_PAS_MULTILINESTRING, String}}},
        {"haskell", {{SCE_HA_KEYWORD, Keyword}, {SCE_HA_RESERVED_OPERATOR, Keyword}, {SCE_HA_NUMBER, Number}, {SCE_HA_STRING, String}, {SCE_HA_CHARACTER, String}, {SCE_HA_STRINGEOL, String}, {SCE_HA_CLASS, Type}, {SCE_HA_CAPITAL, Type}, {SCE_HA_DATA, Type}, {SCE_HA_MODULE, Name}, {SCE_HA_IMPORT, Keyword}, {SCE_HA_INSTANCE, Type}, {SCE_HA_COMMENTLINE, Comment}, {SCE_HA_COMMENTBLOCK, Comment}, {SCE_HA_COMMENTBLOCK2, Comment}, {SCE_HA_COMMENTBLOCK3, Comment}, {SCE_HA_LITERATE_COMMENT, Comment}, {SCE_HA_PRAGMA, Directive}, {SCE_HA_PREPROCESSOR, Directive}}},
        {"fsharp", {{SCE_FSHARP_KEYWORD, Keyword}, {SCE_FSHARP_KEYWORD2, Type}, {SCE_FSHARP_COMMENT, Comment}, {SCE_FSHARP_COMMENTLINE, Comment}, {SCE_FSHARP_PREPROCESSOR, Directive}, {SCE_FSHARP_NUMBER, Number}, {SCE_FSHARP_CHARACTER, String}, {SCE_FSHARP_STRING, String}, {SCE_FSHARP_VERBATIM, String}, {SCE_FSHARP_QUOTATION, String}, {SCE_FSHARP_ATTRIBUTE, Directive}, {SCE_FSHARP_FORMAT_SPEC, Number}}},
        {"dart", {{SCE_DART_COMMENTLINE, Comment}, {SCE_DART_COMMENTLINEDOC, Comment}, {SCE_DART_COMMENTBLOCK, Comment}, {SCE_DART_COMMENTBLOCKDOC, Comment}, {SCE_DART_STRING_SQ, String}, {SCE_DART_STRING_DQ, String}, {SCE_DART_TRIPLE_STRING_SQ, String}, {SCE_DART_TRIPLE_STRING_DQ, String}, {SCE_DART_RAWSTRING_SQ, String}, {SCE_DART_RAWSTRING_DQ, String}, {SCE_DART_TRIPLE_RAWSTRING_SQ, String}, {SCE_DART_TRIPLE_RAWSTRING_DQ, String}, {SCE_DART_STRINGEOL, String}, {SCE_DART_ESCAPECHAR, Number}, {SCE_DART_IDENTIFIER_STRING, Variable}, {SCE_DART_NUMBER, Number}, {SCE_DART_METADATA, Directive}, {SCE_DART_KW_PRIMARY, Keyword}, {SCE_DART_KW_SECONDARY, Keyword}, {SCE_DART_KW_TERTIARY, Keyword}, {SCE_DART_KW_TYPE, Type}}},
        {"julia", {{SCE_JULIA_COMMENT, Comment}, {SCE_JULIA_NUMBER, Number}, {SCE_JULIA_KEYWORD1, Keyword}, {SCE_JULIA_KEYWORD2, Type}, {SCE_JULIA_KEYWORD3, Type}, {SCE_JULIA_CHAR, String}, {SCE_JULIA_STRING, String}, {SCE_JULIA_DOCSTRING, String}, {SCE_JULIA_STRINGLITERAL, String}, {SCE_JULIA_COMMAND, String}, {SCE_JULIA_STRINGINTERP, Variable}, {SCE_JULIA_SYMBOL, Number}, {SCE_JULIA_MACRO, Directive}, {SCE_JULIA_TYPEANNOT, Type}, {SCE_JULIA_LEXERROR, Error}}},
        {"zig", {{SCE_ZIG_COMMENTLINE, Comment}, {SCE_ZIG_COMMENTLINEDOC, Comment}, {SCE_ZIG_COMMENTLINETOP, Comment}, {SCE_ZIG_NUMBER, Number}, {SCE_ZIG_CHARACTER, String}, {SCE_ZIG_STRING, String}, {SCE_ZIG_MULTISTRING, String}, {SCE_ZIG_STRINGEOL, String}, {SCE_ZIG_ESCAPECHAR, Number}, {SCE_ZIG_FUNCTION, Name}, {SCE_ZIG_BUILTIN_FUNCTION, Directive}, {SCE_ZIG_KW_PRIMARY, Keyword}, {SCE_ZIG_KW_SECONDARY, Keyword}, {SCE_ZIG_KW_TERTIARY, Keyword}, {SCE_ZIG_KW_TYPE, Type}}},
        {"nim", {{SCE_NIM_COMMENT, Comment}, {SCE_NIM_COMMENTDOC, Comment}, {SCE_NIM_COMMENTLINE, Comment}, {SCE_NIM_COMMENTLINEDOC, Comment}, {SCE_NIM_NUMBER, Number}, {SCE_NIM_STRING, String}, {SCE_NIM_CHARACTER, String}, {SCE_NIM_TRIPLE, String}, {SCE_NIM_TRIPLEDOUBLE, String}, {SCE_NIM_STRINGEOL, String}, {SCE_NIM_WORD, Keyword}, {SCE_NIM_BACKTICKS, Variable}, {SCE_NIM_FUNCNAME, Name}, {SCE_NIM_NUMERROR, Error}}},
        {"asm", {{SCE_ASM_COMMENT, Comment}, {SCE_ASM_COMMENTBLOCK, Comment}, {SCE_ASM_COMMENTDIRECTIVE, Comment}, {SCE_ASM_NUMBER, Number}, {SCE_ASM_STRING, String}, {SCE_ASM_CHARACTER, String}, {SCE_ASM_STRINGBACKQUOTE, String}, {SCE_ASM_STRINGEOL, String}, {SCE_ASM_CPUINSTRUCTION, Keyword}, {SCE_ASM_MATHINSTRUCTION, Keyword}, {SCE_ASM_EXTINSTRUCTION, Keyword}, {SCE_ASM_REGISTER, Variable}, {SCE_ASM_DIRECTIVE, Directive}, {SCE_ASM_DIRECTIVEOPERAND, Type}}},
        {"latex", {{SCE_L_COMMAND, Keyword}, {SCE_L_SHORTCMD, Keyword}, {SCE_L_TAG, Tag}, {SCE_L_TAG2, Tag}, {SCE_L_MATH, Number}, {SCE_L_MATH2, Number}, {SCE_L_COMMENT, Comment}, {SCE_L_COMMENT2, Comment}, {SCE_L_VERBATIM, String}, {SCE_L_SPECIAL, Directive}, {SCE_L_CMDOPT, Type}, {SCE_L_ERROR, Error}}},
        {"matlab", {{SCE_MATLAB_COMMENT, Comment}, {SCE_MATLAB_COMMAND, Directive}, {SCE_MATLAB_NUMBER, Number}, {SCE_MATLAB_KEYWORD, Keyword}, {SCE_MATLAB_STRING, String}, {SCE_MATLAB_DOUBLEQUOTESTRING, String}}},
        {"registry", {{SCE_REG_COMMENT, Comment}, {SCE_REG_VALUENAME, Tag}, {SCE_REG_STRING, String}, {SCE_REG_HEXDIGIT, Number}, {SCE_REG_VALUETYPE, Keyword}, {SCE_REG_ADDEDKEY, Name}, {SCE_REG_DELETEDKEY, Removed}, {SCE_REG_ESCAPED, Number}, {SCE_REG_KEYPATH_GUID, Variable}, {SCE_REG_STRING_GUID, Variable}}},
        {"fortran", {{SCE_F_COMMENT, Comment}, {SCE_F_NUMBER, Number}, {SCE_F_STRING1, String}, {SCE_F_STRING2, String}, {SCE_F_STRINGEOL, String}, {SCE_F_WORD, Keyword}, {SCE_F_WORD2, Type}, {SCE_F_WORD3, Type}, {SCE_F_PREPROCESSOR, Directive}, {SCE_F_LABEL, Name}}},
        {"tcl", {{SCE_TCL_COMMENT, Comment}, {SCE_TCL_COMMENTLINE, Comment}, {SCE_TCL_COMMENT_BOX, Comment}, {SCE_TCL_BLOCK_COMMENT, Comment}, {SCE_TCL_NUMBER, Number}, {SCE_TCL_WORD_IN_QUOTE, String}, {SCE_TCL_IN_QUOTE, String}, {SCE_TCL_SUBSTITUTION, Variable}, {SCE_TCL_SUB_BRACE, Variable}, {SCE_TCL_MODIFIER, Type}, {SCE_TCL_WORD, Keyword}}},
        {"erlang", {{SCE_ERLANG_COMMENT, Comment}, {SCE_ERLANG_COMMENT_FUNCTION, Comment}, {SCE_ERLANG_COMMENT_MODULE, Comment}, {SCE_ERLANG_COMMENT_DOC, Comment}, {SCE_ERLANG_VARIABLE, Variable}, {SCE_ERLANG_NUMBER, Number}, {SCE_ERLANG_KEYWORD, Keyword}, {SCE_ERLANG_STRING, String}, {SCE_ERLANG_CHARACTER, String}, {SCE_ERLANG_FUNCTION_NAME, Name}, {SCE_ERLANG_MACRO, Directive}, {SCE_ERLANG_PREPROC, Directive}, {SCE_ERLANG_MODULES, Type}, {SCE_ERLANG_MODULES_ATT, Directive}}},
        {"ada", {{SCE_ADA_WORD, Keyword}, {SCE_ADA_NUMBER, Number}, {SCE_ADA_CHARACTER, String}, {SCE_ADA_STRING, String}, {SCE_ADA_STRINGEOL, String}, {SCE_ADA_LABEL, Name}, {SCE_ADA_COMMENTLINE, Comment}, {SCE_ADA_ILLEGAL, Error}}},
        {"d", {{SCE_D_COMMENT, Comment}, {SCE_D_COMMENTLINE, Comment}, {SCE_D_COMMENTDOC, Comment}, {SCE_D_COMMENTNESTED, Comment}, {SCE_D_COMMENTLINEDOC, Comment}, {SCE_D_NUMBER, Number}, {SCE_D_WORD, Keyword}, {SCE_D_WORD2, Type}, {SCE_D_TYPEDEF, Type}, {SCE_D_STRING, String}, {SCE_D_STRINGB, String}, {SCE_D_STRINGR, String}, {SCE_D_STRINGEOL, String}, {SCE_D_CHARACTER, String}}},
        {"verilog", {{SCE_V_COMMENT, Comment}, {SCE_V_COMMENTLINE, Comment}, {SCE_V_COMMENTLINEBANG, Comment}, {SCE_V_NUMBER, Number}, {SCE_V_WORD, Keyword}, {SCE_V_WORD2, Type}, {SCE_V_WORD3, Name}, {SCE_V_STRING, String}, {SCE_V_STRINGEOL, String}, {SCE_V_PREPROCESSOR, Directive}}},
        {"vhdl", {{SCE_VHDL_COMMENT, Comment}, {SCE_VHDL_COMMENTLINEBANG, Comment}, {SCE_VHDL_BLOCK_COMMENT, Comment}, {SCE_VHDL_NUMBER, Number}, {SCE_VHDL_STRING, String}, {SCE_VHDL_STRINGEOL, String}, {SCE_VHDL_KEYWORD, Keyword}, {SCE_VHDL_ATTRIBUTE, Directive}, {SCE_VHDL_STDFUNCTION, Name}, {SCE_VHDL_STDTYPE, Type}}},
        {"gdscript", {{SCE_GD_COMMENTLINE, Comment}, {SCE_GD_COMMENTBLOCK, Comment}, {SCE_GD_NUMBER, Number}, {SCE_GD_STRING, String}, {SCE_GD_CHARACTER, String}, {SCE_GD_TRIPLE, String}, {SCE_GD_TRIPLEDOUBLE, String}, {SCE_GD_STRINGEOL, String}, {SCE_GD_WORD, Keyword}, {SCE_GD_WORD2, Type}, {SCE_GD_CLASSNAME, Name}, {SCE_GD_FUNCNAME, Name}, {SCE_GD_ANNOTATION, Directive}, {SCE_GD_NODEPATH, Variable}}},
        {"inno", {{SCE_INNO_COMMENT, Comment}, {SCE_INNO_COMMENT_PASCAL, Comment}, {SCE_INNO_KEYWORD, Keyword}, {SCE_INNO_KEYWORD_PASCAL, Keyword}, {SCE_INNO_PARAMETER, Tag}, {SCE_INNO_SECTION, Name}, {SCE_INNO_PREPROC, Directive}, {SCE_INNO_INLINE_EXPANSION, Variable}, {SCE_INNO_STRING_DOUBLE, String}, {SCE_INNO_STRING_SINGLE, String}}},
        {"nsis", {{SCE_NSIS_COMMENT, Comment}, {SCE_NSIS_COMMENTBOX, Comment}, {SCE_NSIS_STRINGDQ, String}, {SCE_NSIS_STRINGLQ, String}, {SCE_NSIS_STRINGRQ, String}, {SCE_NSIS_FUNCTION, Keyword}, {SCE_NSIS_VARIABLE, Variable}, {SCE_NSIS_STRINGVAR, Variable}, {SCE_NSIS_LABEL, Name}, {SCE_NSIS_SECTIONDEF, Name}, {SCE_NSIS_FUNCTIONDEF, Name}, {SCE_NSIS_IFDEFINEDEF, Directive}, {SCE_NSIS_MACRODEF, Directive}, {SCE_NSIS_NUMBER, Number}}},
        {"coffeescript", {{SCE_COFFEESCRIPT_COMMENT, Comment}, {SCE_COFFEESCRIPT_COMMENTLINE, Comment}, {SCE_COFFEESCRIPT_COMMENTBLOCK, Comment}, {SCE_COFFEESCRIPT_NUMBER, Number}, {SCE_COFFEESCRIPT_WORD, Keyword}, {SCE_COFFEESCRIPT_WORD2, Type}, {SCE_COFFEESCRIPT_STRING, String}, {SCE_COFFEESCRIPT_CHARACTER, String}, {SCE_COFFEESCRIPT_REGEX, String}, {SCE_COFFEESCRIPT_VERBOSE_REGEX, String}, {SCE_COFFEESCRIPT_INSTANCEPROPERTY, Variable}}},
        {"lisp", {{SCE_LISP_COMMENT, Comment}, {SCE_LISP_MULTI_COMMENT, Comment}, {SCE_LISP_NUMBER, Number}, {SCE_LISP_KEYWORD, Keyword}, {SCE_LISP_KEYWORD_KW, Type}, {SCE_LISP_SYMBOL, Variable}, {SCE_LISP_STRING, String}, {SCE_LISP_STRINGEOL, String}, {SCE_LISP_SPECIAL, Directive}}},
        {"caml", {{SCE_CAML_TAGNAME, Variable}, {SCE_CAML_KEYWORD, Keyword}, {SCE_CAML_KEYWORD2, Type}, {SCE_CAML_KEYWORD3, Type}, {SCE_CAML_NUMBER, Number}, {SCE_CAML_CHAR, String}, {SCE_CAML_STRING, String}, {SCE_CAML_COMMENT, Comment}, {SCE_CAML_COMMENT1, Comment}, {SCE_CAML_COMMENT2, Comment}, {SCE_CAML_COMMENT3, Comment}}},
        {"au3", {{SCE_AU3_COMMENT, Comment}, {SCE_AU3_COMMENTBLOCK, Comment}, {SCE_AU3_NUMBER, Number}, {SCE_AU3_FUNCTION, Name}, {SCE_AU3_KEYWORD, Keyword}, {SCE_AU3_MACRO, Directive}, {SCE_AU3_STRING, String}, {SCE_AU3_VARIABLE, Variable}, {SCE_AU3_PREPROCESSOR, Directive}}},
        {"conf", {{SCE_CONF_COMMENT, Comment}, {SCE_CONF_NUMBER, Number}, {SCE_CONF_IP, Number}, {SCE_CONF_STRING, String}, {SCE_CONF_DIRECTIVE, Keyword}, {SCE_CONF_PARAMETER, Keyword}}},
    };
    return table;
}

const Looks& PhpLooks() { // The page around it, the scripts in it and PHP itself.
    using enum Look;
    static const Looks looks = [] {
        Looks all = LookTable().find("xml")->second;
        const Looks more = {{SCE_HPHP_HSTRING, String}, {SCE_HPHP_SIMPLESTRING, String}, {SCE_HPHP_WORD, Keyword}, {SCE_HPHP_NUMBER, Number}, {SCE_HPHP_VARIABLE, Variable}, {SCE_HPHP_HSTRING_VARIABLE, Variable}, {SCE_HPHP_COMPLEX_VARIABLE, Variable}, {SCE_HPHP_COMMENT, Comment}, {SCE_HPHP_COMMENTLINE, Comment},
                            {SCE_HJ_COMMENT, Comment}, {SCE_HJ_COMMENTLINE, Comment}, {SCE_HJ_COMMENTDOC, Comment}, {SCE_HJ_NUMBER, Number}, {SCE_HJ_KEYWORD, Keyword}, {SCE_HJ_DOUBLESTRING, String}, {SCE_HJ_SINGLESTRING, String}, {SCE_HJ_TEMPLATELITERAL, String}, {SCE_HJ_REGEX, String}};
        all.insert(all.end(), more.begin(), more.end());
        return all;
    }();
    return looks;
}

char Low(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c; }

std::string Lower(std::string_view text) {
    std::string lower(text);
    std::ranges::transform(lower, lower.begin(), Low);
    return lower;
}

// "*.py" or a whole name. Several stars are not needed.
bool Fits(std::string_view pattern, std::string_view name) {
    return pattern.starts_with('*') ? name.size() >= pattern.size() && name.ends_with(pattern.substr(1)) : pattern == name;
}

bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\r'; }

std::string_view Trimmed(std::string_view text) {
    while (!text.empty() && IsSpace(text.front())) text.remove_prefix(1);
    while (!text.empty() && IsSpace(text.back())) text.remove_suffix(1);
    return text;
}

} // namespace

const std::vector<Language>& Languages() { return All(); }

const Language* LanguageOfFile(std::string_view path) {
    const std::size_t slash = path.find_last_of("\\/");
    const std::string name = Lower(slash == std::string_view::npos ? path : path.substr(slash + 1));
    if (name.empty()) return nullptr;
    // The user's own come last, and win.
    for (auto each = All().rbegin(); each != All().rend(); ++each) {
        std::string_view files = each->files;
        while (!files.empty()) {
            const std::size_t end = std::min(files.find(';'), files.size());
            if (Fits(Trimmed(files.substr(0, end)), name)) return &*each;
            files.remove_prefix(std::min(end + 1, files.size()));
        }
    }
    return nullptr;
}

const Language* LanguageNamed(std::string_view name) {
    const std::string wanted = Lower(Trimmed(name));
    if (wanted.empty() || wanted.find(' ') != std::string::npos && std::ranges::none_of(All(), [&](const Language& each) { return Lower(each.name) == wanted; })) return nullptr;
    const auto found = std::ranges::find_if(All(), [&](const Language& each) { return Lower(each.name) == wanted || each.id.find(" " + wanted + " ") != std::string::npos; });
    return found == All().end() ? nullptr : &*found;
}

const Language* LanguageOfFirstLine(std::string_view text) {
    if (text.starts_with("<?php")) return LanguageNamed("php");
    if (!text.starts_with("#!")) return nullptr;
    text = Trimmed(text.substr(2, std::min<std::size_t>(text.find('\n'), 200) - 2));
    // The program's name, or what follows env and its options.
    while (!text.empty()) {
        const std::size_t end = std::min(text.find(' '), text.size());
        std::string_view word = text.substr(0, end);
        text = Trimmed(text.substr(end));
        word = word.substr(word.find_last_of('/') + 1);
        if (word == "env" || word.starts_with('-') || word.find('=') != std::string_view::npos) continue;
        if (const Language* found = LanguageNamed(word)) return found;
        const std::size_t letters = word.find_last_not_of("0123456789."); // python3.13
        return letters == std::string_view::npos ? nullptr : LanguageNamed(word.substr(0, letters + 1));
    }
    return nullptr;
}

const std::vector<std::pair<int, Look>>& LooksOf(std::string_view lexer) {
    static const Looks none;
    if (lexer == "hypertext") return PhpLooks();
    const auto found = LookTable().find(lexer);
    return found == LookTable().end() ? none : found->second;
}

std::string AddLanguage(std::string_view definition) {
    if (All().size() == All().capacity()) return "There are too many languages.";
    if (definition.starts_with("\xEF\xBB\xBF")) definition.remove_prefix(3);
    std::map<std::string, std::string, std::less<>> values;
    while (!definition.empty()) {
        const std::size_t end = std::min(definition.find('\n'), definition.size());
        const std::string_view line = Trimmed(definition.substr(0, end));
        definition.remove_prefix(std::min(end + 1, definition.size()));
        const std::size_t equals = line.find('=');
        if (line.empty() || line.starts_with(';') || line.starts_with('#') || equals == std::string_view::npos) continue;
        std::string& value = values[Lower(Trimmed(line.substr(0, equals)))];
        if (!value.empty()) value += ' '; // Long lists may take several lines.
        value += Trimmed(line.substr(equals + 1));
    }
    if (values["name"].empty()) return "It has no name= line.";
    if (values["files"].empty()) return "It has no files= line.";
    const Language* like = LanguageNamed(values["like"].empty() ? "C++" : values["like"]);
    if (!like) return "like= names no language that MD++ knows.";
    Language made = *like;
    made.name = values["name"];
    made.id = " " + Lower(made.name) + " ";
    made.files = Lower(values["files"]);
    if (values.contains("comment")) made.line = values["comment"];
    if (const std::string block = values["block"]; !block.empty()) { // "/* */"
        const std::size_t space = block.find(' ');
        if (space == std::string::npos) return "block= needs two marks with a space between them.";
        made.open = block.substr(0, space);
        made.close = std::string(Trimmed(std::string_view(block).substr(space)));
    }
    if (made.words.size() < 2) made.words.resize(2);
    if (values.contains("words")) made.words[0] = values["words"];
    if (values.contains("types")) made.words[1] = values["types"];
    All().push_back(std::move(made));
    return {};
}

} // namespace mdpp::editor
