/*****************************************************************************

Copyright (c) 2023, 2024, Alibaba and/or its affiliates. All Rights Reserved.

This program is free software; you can redistribute it and/or modify it under
the terms of the GNU General Public License, version 2.0, as published by the
Free Software Foundation.

This program is also distributed with certain software (including but not
limited to OpenSSL) that is licensed under separate terms, as designated in a
particular file or component or in included license documentation. The authors
of MySQL hereby grant you an additional permission to link the program and
your derivative works with the separately licensed software that they have
included with MySQL.

This program is distributed in the hope that it will be useful, but WITHOUT
ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
FOR A PARTICULAR PURPOSE. See the GNU General Public License, version 2.0,
for more details.

You should have received a copy of the GNU General Public License along with
this program; if not, write to the Free Software Foundation, Inc.,
51 Franklin St, Fifth Floor, Boston, MA 02110-1301  USA

*****************************************************************************/


/**
   mysqlbinlogtailor

   Ver 0.1
   ==========
   This tool is used to truncate binlog at given time, which means all
   the binlog events after the give time is discarded.
   The trncate is inplace, so please use this on a copy of binlog.

   The code is based on mysqlbinlog.cc, and the main reason to invent
   this tool is to manipulate binary logs, so maybe in future more featrue
   will be added in, not just truncate binlog for now, that why use the name
   *mysqlbinlogtailor*, like a tailor for binlog. :-)

*/

#define MYSQL_CLIENT
#undef MYSQL_SERVER
#include "client_priv.h"
#include "my_default.h"
#include <my_time.h>
/* That one is necessary for defines of OPTION_NO_FOREIGN_KEY_CHECKS etc */
#include "query_options.h"
#include <signal.h>
#include <my_dir.h>

/*
  error() is used in macro BINLOG_ERROR which is invoked in
  rpl_gtid.h, hence the early forward declaration.
*/
void error(const char *format, ...) MY_ATTRIBUTE((format(printf, 1, 2)));
static void warning(const char *format, ...) MY_ATTRIBUTE((format(printf, 1, 2)));

static void error_or_warning(const char *format, va_list args, const char *msg)
    MY_ATTRIBUTE((format(printf, 1, 0)));
#if 0
static void sql_print_error(const char *format, ...)
    MY_ATTRIBUTE((format(printf, 1, 2)));
#endif
#include "rpl_gtid.h"
#include "sql/binlog_reader.h"
#include "sql/log_event.h"
// #include "consensus_log_event.h"
// #include "log_event_old.h"
#include "sql_common.h"
#include "my_dir.h"
#include <welcome_copyright_notice.h> // ORACLE_WELCOME_COPYRIGHT_NOTICE
#include "sql_string.h"
#include "my_decimal.h"
#include "rpl_constants.h"
#include "sql/gcn_log_event.h"

#include <algorithm>

using std::min;
using std::max;

#define BIN_LOG_HEADER_SIZE 4U
#define PROBE_HEADER_LEN (EVENT_LEN_OFFSET+4)
#define INTVAR_DYNAMIC_INIT 16
#define INTVAR_DYNAMIC_INCR 1


static char *truncate_datetime_str= NULL;
my_time_t truncate_datetime= MYTIME_MAX_VALUE;
bool binlog_need_checksum= false;
static bool trim_tail_incomplete_trx= 0;
static bool force_append_rotate_event= 0;
static bool show_index_info=0;
static ulonglong truncate_index_from=UINT64_MAX;

/* for polardb_x pitr begin */
#define BITS_FOR_PHYSICAL_TIME 42
#define BITS_FOR_LOGICAL_TIME 16
#define BITS_RESERVED 6

/*
  Max tolerated skew between the physical part of a GCN and the timestamp of
  the Gcn_log_event carrying it. A gross mismatch means the GCN no longer
  tracks wall-clock time: the frozen SYS_GCN case, at the extreme stuck at
  GCN_INITIAL because the data node never received an external GCN, is off
  by decades.

  The window is deliberately wide, one year. The two clocks legitimately
  differ by the delay between the CN assigning the TSO and this data node
  committing the transaction, and a slow or large transaction can stretch that
  well beyond seconds. One year is far above any such delay yet still far below
  the decades-wide frozen-value gap, so it rejects only genuinely unusable
  GCNs. See gcn_seq_usable(). The ULL suffix keeps the product in 64 bits, it
  overflows a 32-bit int.
*/
#define GCN_TS_MAX_SKEW_MS (365ULL * 24 * 60 * 60 * 1000)  /* one year */

static const uint ser_buf_size= 8 + 2 * XIDDATASIZE + 4 * sizeof(long) + 1;
static uint64_t truncate_from_seq_num= UINT64_MAX;
static uint64_t truncate_point_peek_backward= UINT64_MAX;
static uint64_t truncate_point_peek_forward= UINT64_MAX;
/* for polardb_x pitr end */

/* define the variables use in server's cc files, see the at the end of this file */
ulong bytes_sent= 0L, bytes_received= 0L;
ulong mysqld_net_retry_count= 10L;
ulong open_files_limit;
ulong opt_binlog_rows_event_max_size;
uint test_flags= 0;
// static bool force_opt= 0;
bool short_form= 0;
ulong opt_server_id_mask= 0;

char server_version[SERVER_VERSION_LENGTH];

Sid_map *global_sid_map= NULL;
Checkable_rwlock *global_sid_lock= NULL;
Gtid_set *gtid_set_included= NULL;
Gtid_set *gtid_set_excluded= NULL;

/**
  Pointer to the Format_description_log_event of the currently active binlog.

  This will be changed each time a new Format_description_log_event is
  found in the binlog. It is finally destroyed at program termination.
*/
Format_description_log_event* glob_description_event= NULL;

/**
  Exit status for functions in this file.
*/
enum Exit_status {
  /** No error occurred and execution should continue. */
  OK_CONTINUE= 0,
  /** An error occurred and execution should stop. */
  ERROR_STOP,
  /** No error occurred but execution should stop. */
  OK_STOP
};

static struct my_option my_long_options[] =
{
  {"help", '?', "Display this help and exit.",
   0, 0, 0, GET_NO_ARG, NO_ARG, 0, 0, 0, 0, 0, 0},
  {"truncate-datetime", OPT_TRUNCATE_DATETIME,
   "Truncate the binlog at first event having a datetime equal or"
   "posterior to the argument; the argument must be a date and time "
   "in the local time zone, in any format accepted by the MySQL server "
   "for DATETIME and TIMESTAMP types, for example: 2004-12-25 11:25:56 "
   "(you should probably use quotes for your shell to set it properly).",
   &truncate_datetime_str, &truncate_datetime_str,
   0, GET_STR_ALLOC, REQUIRED_ARG, 0, 0, 0, 0, 0, 0},
  {"trim-tail-incomplete-trx", OPT_TRIM_TAIL_INCOMPLETE_TRX,
   "Trim tail incomplete transaction, and append a rotate event at end. "
   "Although transaction can not span two binary logs, there are some situations "
   "that binlog ends with an incomplete transaction, such as crash, or active "
   "binary log.",
   &trim_tail_incomplete_trx, &trim_tail_incomplete_trx, 0,
   GET_BOOL, NO_ARG, 0, 0, 0, 0, 0, 0},
  {"force-append-rotate-event", OPT_APPEND_ROTATE_EVENT,
   "Force appending a rorate event at end of binlog (this option should not be used "
   "together with --truncate-datetime and --trim-tail-incomplete-trx).",
   &force_append_rotate_event, &force_append_rotate_event, 0,
   GET_BOOL, NO_ARG, 0, 0, 0, 0, 0, 0},
  {"show-index-info", OPT_SHOW_INDEX_INFO,
    "Show index info in a binlog, [start_index:start_term, end_index:end_term]",
    &show_index_info, &show_index_info,
    0, GET_BOOL, NO_ARG, 0, 0, 0, 0, 0, 0},
  {"truncate-index-from", OPT_TRUNCATE_INDEX_FROM,
    "Truncate index from start index in a binlog, [start, ...)",
    &truncate_index_from, &truncate_index_from,
    0, GET_ULL, REQUIRED_ARG, -1, 0, UINT64_MAX, 0, 0, 0},
  {"truncate-from-sequence-number", OPT_TRUNCATE_FROM_SEQUENCE_NUMBER,
    "drop all the trx whose sequence number > truncate-from-sequence-number",
    &truncate_from_seq_num, &truncate_from_seq_num,
    0, GET_ULL, REQUIRED_ARG, -1, 0, UINT64_MAX, 0, 0, 0},
  {"truncate-point-peek-backward", OPT_TRUNCATE_POINT_PEEK_BACKWARD,
    "MUST used together with truncate-point-peek-forward to accelerate the job."
    "log events with timestamp (in ms) < truncate-seq-from - truncate-point-peek-backward "
    "can be reserved directly."
    "log events with timestamp > truncate-seq-from + truncate-point-peek-forward "
    "can be dropped directly.",
    &truncate_point_peek_backward, &truncate_point_peek_backward,
    0, GET_ULL, REQUIRED_ARG, -1, 0, UINT64_MAX, 0, 0, 0},
  {"truncate-point-peek-forward", OPT_TRUNCATE_POINT_PEEK_FORWARD,
    "MUST used together with truncate-point-peek-backward to accelerate the job."
    "log events with timestamp (in ms) < truncate-seq-from - truncate-point-peek-backward "
    "can be reserved directly."
    "log events with timestamp > truncate-seq-from + truncate-point-peek-forward "
    "can be dropped directly.",
    &truncate_point_peek_forward, &truncate_point_peek_forward,
    0, GET_ULL, REQUIRED_ARG, -1, 0, UINT64_MAX, 0, 0, 0},
  {"version", 'V', "Print version and exit.", 0, 0, 0, GET_NO_ARG, NO_ARG, 0,
   0, 0, 0, 0, 0},
  {0, 0, 0, 0, 0, 0, GET_NO_ARG, NO_ARG, 0, 0, 0, 0, 0, 0}
};

/**
  Auxiliary function used by error() and warning().

  Prints the given text (normally "WARNING: " or "ERROR: "), followed
  by the given vprintf-style string, followed by a newline.

  @param format Printf-style format string.
  @param args List of arguments for the format string.
  @param msg Text to print before the string.
*/
static void error_or_warning(const char *format, va_list args, const char *msg)
{
  fprintf(stderr, "%s: ", msg);
  vfprintf(stderr, format, args);
  fprintf(stderr, "\n");
}

/**
  Prints a message to stderr, prefixed with the text "ERROR: " and
  suffixed with a newline.

  @param format Printf-style format string, followed by printf
  varargs.
*/
void error(const char *format,...)
{
  va_list args;
  va_start(args, format);
  error_or_warning(format, args, "ERROR");
  va_end(args);
}

#if 0
/**
  This function is used in log_event.cc to report errors.

  @param format Printf-style format string, followed by printf
  varargs.
*/
static void sql_print_error(const char *format,...)
{
  va_list args;
  va_start(args, format);
  error_or_warning(format, args, "ERROR");
  va_end(args);
}
#endif
/**
  Prints a message to stderr, prefixed with the text "WARNING: " and
  suffixed with a newline.

  @param format Printf-style format string, followed by printf
  varargs.
*/
static void warning(const char *format,...)
{
  va_list args;
  va_start(args, format);
  error_or_warning(format, args, "WARNING");
  va_end(args);
}

static void print_version()
{
  printf("%s Ver 0.5 for %s at %s\n", my_progname, SYSTEM_TYPE, MACHINE_TYPE);
}


static void usage()
{
  print_version();
  printf("\
Manipulates a MySQL binary log file in request manner, such as truncate to\n\
a given datetime.\n\n");
  printf("Usage: %s [options] log-files\n", my_progname);
  my_print_help(my_long_options);
  my_print_variables(my_long_options);
}


static my_time_t convert_str_to_timestamp(const char* str)
{
  MYSQL_TIME_STATUS status;
  MYSQL_TIME l_time;
  long dummy_my_timezone;
  bool dummy_in_dst_time_gap;
  /* We require a total specification (date AND time) */
  if (str_to_datetime(str, (uint) strlen(str), &l_time, 0, &status) ||
      l_time.time_type != MYSQL_TIMESTAMP_DATETIME || status.warnings)
  {
    error("Incorrect date and time argument: %s", str);
    exit(1);
  }
  /*
    Note that Feb 30th, Apr 31st cause no error messages and are mapped to
    the next existing day, like in mysqld. Maybe this could be changed when
    mysqld is changed too (with its "strict" mode?).
  */
  return
    my_system_gmt_sec(l_time, &dummy_my_timezone, &dummy_in_dst_time_gap);
}


extern "C" bool
get_one_option(int optid, const struct my_option *opt __attribute__((unused)),
               char *)
{
  switch (optid) {
  case OPT_TRUNCATE_DATETIME:
    truncate_datetime= convert_str_to_timestamp(truncate_datetime_str);
    break;
  case 'V':
    print_version();
    exit(0);
  case '?':
    usage();
    exit(0);
  }
  return 0;
}

static int parse_args(int *argc, char*** argv)
{
  int ho_error;
  if ((ho_error=handle_options(argc, argv, my_long_options, get_one_option)))
    exit(ho_error);
  return 0;
}

/* check whether is the very last event and invalid */
static bool is_tail_invalid_event(IO_CACHE* file,
                                      const Format_description_log_event
                                      *description_event,
                                      my_off_t file_size)
{
  my_off_t pos = my_b_tell(file);
  uint header_size= min<uint>(description_event->common_header_len,
                              LOG_EVENT_MINIMAL_HEADER_LEN);
  /* can not parse a valid header */
  if (pos + header_size > file_size)
  {
    return true;
  }

  char head[LOG_EVENT_MINIMAL_HEADER_LEN];
  /* TODO this rarely happened and is a fatal error */
  if (unlikely(my_b_read(file, (uchar *) head, header_size)))
  {
    return true;
  }
  else
  {
    ulong data_len = uint4korr(head + EVENT_LEN_OFFSET);
    if (pos + data_len > file_size)
      return true;
  }
  return false;
}

/**
  Reads the @c Format_description_log_event from the beginning of a
  local input file.

  If this is an old binlog, a fake @c Format_description_event is created,
  in other case, it is assumed that a @c Format_description_log_event will
  be found when reading events the usual way.

  @param file The file to which a @c Format_description_log_event will
  be printed.

  @retval ERROR_STOP An error occurred - the program should terminate.
  @retval OK_CONTINUE No error, the program should continue.
*/

static Exit_status check_header(IO_CACHE* file, my_off_t* size)

{
  DBUG_ENTER("check_header");
  uchar header[BIN_LOG_HEADER_SIZE];
  uchar buf[PROBE_HEADER_LEN];
  my_off_t tmp_pos, pos;
  MY_STAT my_file_stat;

  delete glob_description_event;
  if (!(glob_description_event= new Format_description_log_event()))
  {
    error("Failed creating Format_description_log_event; out of memory?");
    DBUG_RETURN(ERROR_STOP);
  }

  /* hold the old position */
  pos= my_b_tell(file);

  /* fstat the file to check if the file is a regular file. */
  if (my_fstat(file->file, &my_file_stat) == -1)
  {
    error("Unable to stat the file.");
    DBUG_RETURN(ERROR_STOP);
  }
  *size = my_file_stat.st_size;

  if ((my_file_stat.st_mode & S_IFMT) == S_IFREG)
    my_b_seek(file, (my_off_t)0);

  /* check if it is a binlog file, BINLOG_MAGIC !!! */
  if (my_b_read(file, header, sizeof(header)))
  {
    error("Failed reading header; probably an empty file.");
    DBUG_RETURN(ERROR_STOP);
  }
  if (memcmp(header, BINLOG_MAGIC, sizeof(header)))
  {
    error("File is not a binary log file.");
    DBUG_RETURN(ERROR_STOP);
  }

  /**
    We need to read the first events of the log, those around offset 4,
    to dertermine the binlog fomart version, whether it's the v1(3.23)
    or v3(4.x). v4 format will be handled in truncate_binlog.
   */
    tmp_pos= my_b_tell(file);
    if (my_b_read(file, buf, sizeof(buf)))
    {
      error("Could not read entry at offset %llu: "
            "Error in log format or read error.", (ulonglong)tmp_pos);
      DBUG_RETURN(ERROR_STOP);
    }
    else
    {
      /* always test for a Start_v3 */
      if (buf[EVENT_TYPE_OFFSET] == binary_log::START_EVENT_V3)
      {
        /* This is 3.23 or 4.x */
        if (uint4korr(buf + EVENT_LEN_OFFSET) <
            (LOG_EVENT_MINIMAL_HEADER_LEN + Binary_log_event::START_V3_HEADER_LEN))
        {
          /* This is 3.23 (format 1) */
          delete glob_description_event;
          if (!(glob_description_event= new Format_description_log_event()))
          {
            error("Failed creating Format_description_log_event; "
                  "out of memory?");
            DBUG_RETURN(ERROR_STOP);
          }
        }
      }
    }
    my_b_seek(file, pos);
    DBUG_RETURN(OK_CONTINUE);
}

/**
  Append a Rotate_log_event to a binlog after specified position.

  @param[in] logname Name of the binlog.
  @param[in] pos Position to append after.

  @retval ERROR_STOP An error occurred - the program should terminate.
  @retval OK_CONTINUE No error, the program should continue.
*/
/*
static Exit_status append_rotate_event(const char* logname, my_off_t pos)
{
  File fd= -1;
  IO_CACHE cache, *file= &cache;
  Exit_status retval= OK_CONTINUE;
  Rotate_log_event* ev= NULL;

  if ((fd= my_open(logname, O_RDWR | O_BINARY, MYF(MY_WME))) < 0)
    return ERROR_STOP;

  if (init_io_cache(file, fd, 0, WRITE_CACHE, pos, 0,
                    MYF(MY_WME | MY_NABP)))
  {
    my_close(fd, MYF(MY_WME));
    return ERROR_STOP;
  }

  ev= new Rotate_log_event(logname + dirname_length(logname),
                           0, pos, Rotate_log_event::DUP_NAME);

  // ev->write() will update log_pos to correct value when log_pos is 0
  ev->common_header->log_pos= 0;
  if (ev->write(file))
    retval= ERROR_STOP;

  if (end_io_cache(file))
    retval= ERROR_STOP;

  if (fd >= 0)
    my_close(fd, MYF(MY_WME));

  return retval;
}
*/

/* whether this event starts a group */
bool starts_group(Log_event *ev)
{
  Log_event_type ev_type= ev->get_type_code();

  /* consensus log event always starts a group */
  if (ev_type == binary_log::CONSENSUS_LOG_EVENT)
  {
    return true;
  }

  return false;
}

/* whether this event ends a group */
bool ends_group(Log_event *ev)
{
  Log_event_type ev_type= ev->get_type_code();

  if (ev_type == binary_log::QUERY_EVENT)
  {
    return ((Query_log_event*) ev)->ends_group();
  }
  /* xid event always ends a group */
  else if (ev_type == binary_log::XID_EVENT)
  {
    return true;
  }
  return false;
}

/* truncate at given position and append a rotate event after that */
static bool do_truncate_and_append(const File fd,
                                   const char* logname,
                                   const my_off_t pos)
{
  bool ret= false;
  char llbuff[21];

  if (my_chsize(fd, pos, 0, MYF(MY_WME)))
  {
    error("Failed to truncate binlog '%s' to '%s'.",
          logname, llstr(pos,llbuff));
    ret= true;
  }
  else
  {
    // if (append_rotate_event(logname, pos) != OK_CONTINUE)
    // {
    //   error("Failed to append Rotate_log_event to '%s' after '%s'.",
    //       logname, llstr(pos, llbuff));
    //   ret= true;
    // }
    printf("binlog '%s' truncated to '%s'.\n", logname, llstr(pos, llbuff));
  }

  return ret;
}

/**
   Two things are done in this class:
   - rewrite the database name in event_data if rewrite option is configured.
   - Skip the extra BINLOG_MAGIC when reading event data if
     m_multiple_binlog_magic is set. It is used for the case when users feed
     more than one binlog files through stdin.
 */
class Mysqlbinlog_event_data_istream : public Binlog_event_data_istream {
 public:
  using Binlog_event_data_istream::Binlog_event_data_istream;

  template <class ALLOCATOR>
  bool read_event_data(unsigned char **buffer, unsigned int *length,
                       ALLOCATOR *allocator, bool verify_checksum,
                       enum_binlog_checksum_alg checksum_alg) {
    return Binlog_event_data_istream::read_event_data(
               buffer, length, allocator, verify_checksum, checksum_alg);
    // || rewrite_db(buffer, length);
  }

  void set_multi_binlog_magic() { m_multi_binlog_magic = true; }

 private:
  bool m_multi_binlog_magic = false;
#if 0
  bool rewrite_db(unsigned char **buffer, unsigned int *length) {
    ulong len = *length;
    if (rewrite_db_filter(reinterpret_cast<char **>(buffer), &len,
                          glob_description_event)) {
      error("Error applying filter while reading event");
      return m_error->set_type(Binlog_read_error::MEM_ALLOCATE);
    }
    DBUG_ASSERT(len < UINT_MAX);
    *length = static_cast<unsigned int>(len);
    return false;
  }
#endif
  bool read_event_header() override {
    if (Binlog_event_data_istream::read_event_header()) return true;
    /*
      If there are more than one binlog files in the stdin, it checks and skips
      the binlog magic heads of following binlog files.
    */
    if (m_multi_binlog_magic &&
        memcmp(m_header, BINLOG_MAGIC, BINLOG_MAGIC_SIZE) == 0) {
      size_t header_len = LOG_EVENT_MINIMAL_HEADER_LEN - BINLOG_MAGIC_SIZE;

      // Remove BINLOG_MAGIC from m_header
      memmove(m_header, m_header + BINLOG_MAGIC_SIZE, header_len);
      // Read the left BINLOG_MAGIC_SIZE bytes of the header
      return read_fixed_length<Binlog_read_error::TRUNC_EVENT>(
          m_header + header_len, BINLOG_MAGIC_SIZE);
    }
    return false;
  }
};

class Mysqlbinlog_ifile : public Basic_binlog_ifile {
 public:
  using Basic_binlog_ifile::Basic_binlog_ifile;

 private:
  std::unique_ptr<Basic_seekable_istream> open_file(
      const char *file_name) override {
    // if (file_name && strcmp(file_name, "-") != 0) {
      IO_CACHE_istream *iocache = new IO_CACHE_istream;
      if (iocache->open(
#ifdef HAVE_PSI_INTERFACE
              PSI_NOT_INSTRUMENTED, PSI_NOT_INSTRUMENTED,
#endif
              file_name, MYF(MY_WME | MY_NABP))) {
        delete iocache;
        return nullptr;
      }
      return std::unique_ptr<Basic_seekable_istream>(iocache);
#if 0
    } else {
      std::string errmsg;
      Stdin_binlog_istream *standard_in = new Stdin_binlog_istream;
      if (standard_in->open(&errmsg)) {
        error("%s", errmsg.c_str());
        delete standard_in;
        return nullptr;
      }
      return std::unique_ptr<Basic_seekable_istream>(standard_in);
    }
#endif
  }
};

typedef Basic_binlog_file_reader<
    Mysqlbinlog_ifile, Mysqlbinlog_event_data_istream,
    Binlog_event_object_istream, Default_binlog_event_allocator>
    Mysqlbinlog_file_reader;


/**
  @brief event_data appended to result_file. 
         The log_pos in log_event's common_header will be adjusted.
         Also the checksum is re-calculated in that scenario.
  @return 0 for OK, others for FAIL
*/
int append_event_data(uchar *data, size_t data_len, FILE *result_file)
{
  auto curr_pos = my_ftell(result_file) + data_len;
  int4store(data + LOG_POS_OFFSET, curr_pos);

  if (glob_description_event->common_footer->checksum_alg != binary_log::BINLOG_CHECKSUM_ALG_OFF) {
    uint32_t computed= checksum_crc32(0L, NULL, 0);
    computed= checksum_crc32(computed, data, data_len - BINLOG_CHECKSUM_LEN);
    int4store(data + data_len - BINLOG_CHECKSUM_LEN, computed);
  }
  return my_fwrite(result_file, data, data_len, MYF(MY_NABP));
}

/**
  @brief append empty trans events to result_file
         with consensus_log_event + consensus_empty_event
  @return 0 for OK, others for FAIL
*/
int append_empty_trans_events(Consensus_log_event *ev, uchar *empty_event_data, 
        const size_t empty_event_data_size, FILE *result_file)
{
  uchar *buf= (uchar*)ev->temp_buf;
  const uint64_t trunc_ts = (truncate_from_seq_num >> (BITS_FOR_LOGICAL_TIME + BITS_RESERVED)) / 1000;

  //update empty event timestamp and server id
  int4store(empty_event_data, trunc_ts);
  memcpy(empty_event_data + SERVER_ID_OFFSET, buf + SERVER_ID_OFFSET, 4);

  //consensus log event body
  //  LOG_EVENT_HEADER_LEN
  //  ENCODED_FLAG_LENGTH
  //  ENCODED_TERM_LENGTH
  //  ENCODED_INDEX_LENGTH
  //  ENCODED_LENGTH_LENGTH
  //  ENCODED_RESERVE_LENGTH
  auto flag_pos = LOG_EVENT_HEADER_LEN;
  auto length_pos = flag_pos + Consensus_log_event::ENCODED_FLAG_LENGTH
                             + Consensus_log_event::ENCODED_TERM_LENGTH
                             + Consensus_log_event::ENCODED_INDEX_LENGTH;
  auto reseve_pos = length_pos + Consensus_log_event::ENCODED_LENGTH_LENGTH;
  int4store(buf, trunc_ts);
  int4store(buf + flag_pos, 0);
  int4store(buf + length_pos, empty_event_data_size);
  int4store(buf + reseve_pos, 0);

  return append_event_data(buf, ev->get_event_len(), result_file) ||
         append_event_data(empty_event_data, empty_event_data_size, result_file);
}

/**
  @brief gcn_seq_usable. Check a GCN can be compared against
                         truncate-from-sequence-number.

         Every GCN written by a PolarDB-X DN is TSO shaped, no matter whether
         its source is assigned (from CN) or automatic (local SYS_GCN), so the
         value itself is normally a valid truncation key. It stops being one
         when SYS_GCN freezes: a DN that no longer receives an external GCN has
         nothing to advance it (there is no wall-clock driver), so every
         automatic GCN repeats one value; a DN that never received one is stuck
         at GCN_INITIAL.

         This check only catches the gross case, where the frozen value is far
         off the event time axis (GCN_INITIAL is off by decades) and would
         otherwise make "seq > truncate_from_seq_num" always false and silently
         truncate nothing. A value frozen more recently than GCN_TS_MAX_SKEW_MS
         is not rejected here; need_skip()'s trunc_ts_up shortcut bounds that
         case hole-safely instead.

  @param gcn      [in] GCN taken from a Gcn_log_event
  @param local_ts [in] Unix timestamp in ms of that same Gcn_log_event

  @return true if gcn can be used as a truncation key; false to fall back
          to local_ts
*/
static bool gcn_seq_usable(uint64_t gcn, uint64_t local_ts)
{
  uint64_t gcn_ts= gcn >> (BITS_FOR_LOGICAL_TIME + BITS_RESERVED);
  uint64_t skew= gcn_ts > local_ts ? gcn_ts - local_ts : local_ts - gcn_ts;

  if (skew <= GCN_TS_MAX_SKEW_MS)
    return true;

  /* Warn once, a silent downgrade to timestamp precision is worse than noisy */
  static bool warned= false;
  if (!warned)
  {
    warned= true;
    warning("GCN %llu (physical time %llu ms) is %llu ms away from the log "
            "event timestamp %llu ms, it is not comparable with "
            "--truncate-from-sequence-number. Falling back to timestamp based "
            "truncation, whose resolution is only one second. Check that the "
            "data node has a global commit number assigned by the CN.",
            (unsigned long long)gcn, (unsigned long long)gcn_ts,
            (unsigned long long)skew, (unsigned long long)local_ts);
  }
  return false;
}

/**
  @brief need_skip. Check a consensus group should be skipped or not.

        timeline(trunc_ts):
        ------------------------------------------------------------------->>
        trunc_ts_low ^                  trunc_ts_up ^
        |<--- reserve --->|<--- judge by local_ts or seq --->|<--- drop --->|

        The trunc_ts_up drop is by local_ts alone, so it also caps a GCN that
        slipped past gcn_seq_usable() with a recently frozen SYS_GCN: the kept
        set stays a local_ts prefix (hole-safe), at worst keeping up to
        (trunc_ts_up - trunc_ts) of extra data.

  @param local_ts [in] Unix timestamp in the last log_event of the consensus
                       group. There's always a valid local_ts. Note it only
                       has one second resolution, the microsecond part of a
                       log event header is not persisted in the binlog.
  @param seq      [in] GCN set by Gcn_log_event in the consensus group, or 0
                       when the group carries no usable GCN. Preferred over
                       local_ts whenever it is non zero, because a GCN is a
                       millisecond resolution commit order key while local_ts
                       is only the second in which the statement ran.
  @param trunc_ts_low [in] Log events with local_ts <= trunc_ts_low
                                is reserved.
  @param trunc_ts_up [in] Log events with local_ts > trunc_ts_up is
                              dropped.
  @param trunc_ts [in] Unix timestamp in truncate-from-sequence-number

  @return true for skip; false for not skip;
*/
bool need_skip(uint64_t local_ts, uint64_t seq, uint64_t trunc_ts_low,
               uint64_t trunc_ts_up, uint64_t trunc_ts)
{
  if (local_ts <= trunc_ts_low)
    return false;
  
  if (local_ts > trunc_ts_up)
    return true;

  if (seq > 0) {
    return seq > truncate_from_seq_num;
  } else {
    return local_ts > trunc_ts;
  }
}

template<typename K, typename V>
class MultiValueMap {
private:
    std::unordered_map<K, std::vector<V>> data;

public:
  void insert(const K& key, const V& value) {
    data[key].push_back(value);
  }
  V* get_first_value_ptr(const K& key) {
    auto it = data.find(key);
    if (it != data.end() && !it->second.empty()) {
      return &it->second.front();
    }
    return nullptr;
  }
  void erase_all(const K& key) {
    data.erase(key);
  }

  template<typename Func>
  void for_each_key_values(const K& key, Func func) const {
    auto it = data.find(key);
    if (it != data.end() && !it->second.empty()) {
      for (const auto& value : it->second) {
        func(value);
      }
    }
  }

  template<typename Func>
  void for_each_all_values(Func func) const {
    for (const auto& pair : data) {
      for (const auto& value : pair.second) {
        func(value);
      }
    }
  }

  size_t total_value_count() const {
    return std::accumulate(data.begin(), data.end(), size_t(0),
        [](size_t sum, const auto& pair) {
            return sum + pair.second.size();
        });
  }
};

/**
  @brief collect_index_to_skip collect all the consensus indexes to be skipped
                               and save them in skipped_indexes

  @param skipped_indexes [out] where the indexes to be skipped are saved
  @param file [in] binlog file handler

  @return OK_STOP for success; ERROR_STOP for failure;
*/
static Exit_status collect_index_to_skip(
        Mysqlbinlog_file_reader *reader,
        std::set<uint64_t> &skipped_indexes,
        MultiValueMap<std::string, uint64_t> &prepared_xids)
{
  uint64_t trunc_ts= truncate_from_seq_num >>
                       (BITS_FOR_LOGICAL_TIME + BITS_RESERVED);
  /*
    Saturate instead of wrapping around. A peek value close to UINT64_MAX
    makes trunc_ts - peek underflow and trunc_ts + peek overflow, which
    inverts the window: both shortcut branches in need_skip() then cover the
    whole value range, the seq comparison becomes unreachable and truncation
    silently degrades to the one second resolution of local_ts. main() only
    enters this path when all three truncate options are given explicitly, so
    the UINT64_MAX defaults never reach here, but a caller passing a very
    large window still would.
  */
  uint64_t trunc_ts_low= truncate_point_peek_backward >= trunc_ts
                           ? 0 : trunc_ts - truncate_point_peek_backward;
  uint64_t trunc_ts_up= truncate_point_peek_forward > UINT64_MAX - trunc_ts
                           ? UINT64_MAX : trunc_ts + truncate_point_peek_forward;

  uint64_t index= 0;
  uint64_t seq= 0, local_ts= 0;
  uint64_t trx_first_index= 0;
  bool in_large_trx= false;
  bool trx_need_trunc= false;

  for (;;)
  {
    Log_event *ev= NULL;
    my_off_t old_off= my_b_tell(reader->get_io_cache());
    reader->set_format_description_event(*glob_description_event);
    ev = reader->read_event_object();
    if (!ev)
    {
      if (reader->get_io_cache()->error)
      {
        error("%s Could not read entry at offset %llu: "
            "Error in log format or read error.", __func__, old_off);
        return ERROR_STOP;
      }
      return OK_CONTINUE;
    }

    local_ts= 1000*ev->common_header->when.tv_sec +
              ev->common_header->when.tv_usec/1000;

    Log_event_type type= ev->get_type_code();

    switch(type) {
      case binary_log::PREVIOUS_GTIDS_LOG_EVENT:
      case binary_log::PREVIOUS_CONSENSUS_INDEX_LOG_EVENT:
      case binary_log::CONSENSUS_CLUSTER_INFO_EVENT:
      case binary_log::CONSENSUS_EMPTY_EVENT:
      case binary_log::ROTATE_EVENT: {
        break;
      }

      case binary_log::CONSENSUS_LOG_EVENT: {
        Consensus_log_event *cons_ev = (Consensus_log_event *)ev;
        index = cons_ev->get_index();
        if (trx_need_trunc)
          skipped_indexes.insert(index);

        if ((cons_ev->get_flag() & Consensus_log_event_flag::FLAG_LARGE_TRX)) {
          if (!in_large_trx) {
            trx_first_index = index;
            seq = 0;
            in_large_trx = true;
            trx_need_trunc = false;
          }
        } else {//normal or large trx end
          if (!in_large_trx) {
            trx_first_index = index;
            seq = 0;
          }
          in_large_trx = false;
          trx_need_trunc = false;
        }
        break;
      }
      case binary_log::GCN_LOG_EVENT: {
        Gcn_log_event *gcn_ev = dynamic_cast<Gcn_log_event *>(ev);
        /*
          Any GCN is a valid truncation key, do not look at how it was
          sourced. csr()/FLAG_GCN_ASSIGNED only tells whether the value came
          from outside, it does not tell whether the value is TSO shaped:
            - a single shard trx and an "XA COMMIT ONE PHASE" carry an
              automatic GCN which *is* their authoritative commit GCN
            - an async commit carries an external HLC GCN that is
              deliberately tagged CSR_AUTOMATIC
            - an XA prepare carries an automatic GCN which is a lower bound of
              the eventual commit GCN, so dropping on "seq > trunc" is safe
              and the XA pairing below fixes the opposite direction
          Dropping the GCN here degrades the whole transaction to the one
          second resolution of the event timestamp.
        */
        seq = ((gcn_ev->have_gcn() && gcn_seq_usable(gcn_ev->gcn, local_ts))
               ? gcn_ev->gcn : 0);
        [[fallthrough]]; //continue check in default branch
      }
      default: {
        if (skipped_indexes.find(index) != skipped_indexes.end()) {
          //already truncated
        } else if (need_skip(local_ts, seq, trunc_ts_low, trunc_ts_up, trunc_ts)) {
          skipped_indexes.insert(index);

          //if in large trx, all tailor index need trunc
          trx_need_trunc = in_large_trx;
          //if any event need trunc, all prev index in same trx need trunc
          for(auto i = trx_first_index; i < index; i++)
            skipped_indexes.insert(i);
        }

        /*
          not all gcn has tso for xa trx:
            normal xa: prepare has no tso, commit has tso
            async  xa: prepare has tso, commit has no tso
          If xa prepare or xa commit truncated, total xa need to be truncated.
        */
        XA_prepare_log_event *xev = nullptr;
        Query_log_event *qev = nullptr;
        if (binary_log::XA_PREPARE_LOG_EVENT == type &&
            !!(xev = dynamic_cast<XA_prepare_log_event*>(ev)) &&
            !xev->is_one_phase()) {
          //save all prepared xa, and remove it after xa commit
          char buf[ser_buf_size + 1]= {0};
          xev->get_serialize_xid(buf);
          std::string s(buf);
          for(auto i = trx_first_index; i <= index; i++) {
            prepared_xids.insert(s, i);
          }
        } else if (binary_log::QUERY_EVENT == type &&
                   !!(qev = dynamic_cast<Query_log_event*>(ev)) &&
                   (qev->is_query_prefix_match(STRING_WITH_LEN("XA COMMIT")) ||
                    qev->is_query_prefix_match(STRING_WITH_LEN("XA ROLLBACK")))) {
          char *q= const_cast<char*>(qev->query);
          char *last_str= NULL;
          while(q) {
            last_str= strsep(&q, " ");
          }
          std::string s(last_str);
          uint64_t *tmp_first_index = prepared_xids.get_first_value_ptr(s);
          if (tmp_first_index != nullptr) {
            // If xa prepare truncated, xa commit need to be truncated.
            if (skipped_indexes.find(*tmp_first_index) != skipped_indexes.end()) {
              skipped_indexes.insert(index);
              //printf("---xa prepare %lu truncated, xa commit %lu need to be truncated\n", *tmp_first_index, index);

            // If xa commit truncated, xa prepare need to be truncated.
            } else if (skipped_indexes.find(index) != skipped_indexes.end()) {
              prepared_xids.for_each_key_values(s, [&](const uint64_t &prepared_index) {
                skipped_indexes.insert(prepared_index);
                //printf("---xa commit %lu truncated, xa prepare %lu need to be truncated\n", index, prepared_index);
              });
            }

            // erase this xa in prepared_xids in case of same name xa
            prepared_xids.erase_all(s);
          }
        }
        break;
      }
    }

    delete ev;
    ev= NULL;
  }

  return ERROR_STOP;
}

/**
  @brief truncate file to new position
  @return 0 for success; -1 for failure with errno set appropriately
*/
int truncate_file(FILE *fp, my_off_t new_pos) {
  /* Validate input parameters */
  if (fp == NULL) return -1;

  /* Flush buffers to ensure consistency before truncation */
  if (fflush(fp) != 0) return -1;

  int fd = fileno(fp);

  /* errno already set by fileno */
  if (fd == -1) return -1;

  /* Truncate the file */
  if (ftruncate(fd, (off_t)new_pos) != 0) return -1;

  /*
    After truncation, reset the file position indicator.
    Instead of always seeking to end (SEEK_END), seek to the new position
    which is more appropriate since we just set the file size to new_pos.
  */
  if (fseeko(fp, (off_t)new_pos, SEEK_SET) != 0)
    return -1;

  /* Flush buffers to ensure consistency after truncation */
  if (fflush(fp) != 0) return -1;

  /* Clear error indicators on the stream */
  clearerr(fp);
  return 0;
}

/**
  @brief filter_binlog_by_index_low If a consensus group's consensus index is
                                    in skipped_indexes, drop all the log
                                    events under the group. Reserve the rest to
                                    a new binlog file.

  @param skipped_indexes [in] indexes to be skipped
  @param file [in]  source binlog file handler
  @param result_file dest binlog file handler

  @return OK_STOP for success; ERROR_STOP for failure
*/
static Exit_status filter_binlog_by_index_low(
        std::set<uint64_t> &skipped_indexes,
        Mysqlbinlog_file_reader *reader,
        const bool is_end_file,
        uchar *empty_event_data,
        const size_t empty_event_data_size,
        FILE *result_file)
{
  uint64_t index = 0, last_unskipped_index = 0;
  my_off_t last_unskipped_pos = 0;
  bool skip = false;
  uint64_t skipped_index_count = 0, skipped_log_event_count = 0,
           skipped_bytes = 0;

  for (;;)
  {
    my_off_t old_off= my_b_tell(reader->get_io_cache());
    Log_event *ev = reader->read_event_object();
    if (!ev) {
      printf("skipped index count:%lu, skipped log_events count:%lu, "
             "skipped bytes %lu, last_unskipped_index:%lu\n",
          skipped_index_count, skipped_log_event_count,
          skipped_bytes, last_unskipped_index);
      if (reader->get_io_cache()->error) {
        error("%s Could not read entry at offset %llu: "
            "Error in log format or read error.", __func__, old_off);
        return ERROR_STOP;
      }

      if (is_end_file && last_unskipped_pos > 0) {
        if (truncate_file(result_file, last_unskipped_pos))
          printf("Could not truncate_file to %llu, %s, still ok\n",
                last_unskipped_pos, strerror(errno));
        else
          printf("truncate end file to pos %llu\n", last_unskipped_pos);
      }
      return OK_CONTINUE;
    }

    if (ev->get_type_code() == binary_log::CONSENSUS_LOG_EVENT) {
      Consensus_log_event *cons_ev = (Consensus_log_event *)ev;
      index = cons_ev->get_index();
      std::set<uint64_t>::iterator it = skipped_indexes.find(index);
      if (it != skipped_indexes.end()) {
        skipped_indexes.erase(it);
        skipped_index_count++;
        skip = true;
      } else {
        skip = false;
        last_unskipped_index = index;
      }
    } else if (ev->get_type_code() == binary_log::ROTATE_EVENT)
      skip = false;

    if (skip) {
      if (ev->get_type_code() == binary_log::CONSENSUS_LOG_EVENT &&
          append_empty_trans_events((Consensus_log_event *)ev,
                                      empty_event_data,
                                      empty_event_data_size, 
                                      result_file)) {
        error("failed to append_empty_trans_events, index=%lu, pos=%llu\n", index, old_off);
        return (ERROR_STOP);
      }
      skipped_bytes += ev->get_event_len();
      skipped_log_event_count++;
      //printf("Skip event %lu for consensus index=%lu, pos=%llu\n", skipped_log_event_count, index, old_off);
    } else {
      if (append_event_data((uchar*)ev->temp_buf, ev->get_event_len(), result_file)) {
        error("failed to append_event_data, index=%lu, pos=%llu\n", index, old_off);
        return (ERROR_STOP);
      }
      if (ev->get_type_code() != binary_log::ROTATE_EVENT)
        last_unskipped_pos = my_ftell(result_file);
    }

    delete ev;
    ev= NULL;
  }
}

static Exit_status open_file_and_io_cache(const char *logname,
                                          Mysqlbinlog_file_reader *reader) {
  Exit_status retval= OK_CONTINUE;
  my_off_t file_size= 0;
  if (!logname || !reader) return OK_STOP;

  Format_description_log_event *fdle = nullptr;
  if (reader->open(logname, 0, &fdle)) {
    error("%s", reader->get_error_str());
    goto err;
  }

  /* determine the binlog version, i.e. the glob_description_event */
  if ((retval= check_header(reader->get_io_cache(), &file_size)) != OK_CONTINUE)
    goto err;

  if (!glob_description_event || !glob_description_event->is_valid())
  {
    error("Invalid Format_description log event; could be out of memory.");
    goto err;
  }
  return OK_CONTINUE;

err:
  return ERROR_STOP;
}

static Exit_status collecting(const char* logname,
                              std::set<uint64_t>& skipped_indexes,
                              MultiValueMap<std::string, uint64_t> &prepared_xids)
{
  ulong max_event_size = 0;
  mysql_get_option(NULL, MYSQL_OPT_MAX_ALLOWED_PACKET, &max_event_size);
  Mysqlbinlog_file_reader *reader = new Mysqlbinlog_file_reader(true,
                                                  max_event_size);
  Log_event *ev= NULL;
  Exit_status retval = open_file_and_io_cache(logname, reader);
  my_off_t old_off = 0;
  if (retval != OK_CONTINUE) goto end;

  old_off = my_b_tell(reader->get_io_cache());
  reader->set_format_description_event(*glob_description_event);
  ev = reader->read_event_object();
  if (!ev)
  {
    if (reader->get_io_cache()->error)
    {
      error("could not read entry at offset %llu: "
          "error in log format or read error.", old_off);
      retval= ERROR_STOP;
      goto end;
    }
  }
  else if (ev->get_type_code() == binary_log::FORMAT_DESCRIPTION_EVENT)
  {
    // the first log_event must be format_description_event
    delete glob_description_event;
    glob_description_event= (Format_description_log_event*) ev;
    reader->set_format_description_event(*glob_description_event);
  }
  else
  {
    // binlog file currupted
    retval= ERROR_STOP;
    goto end;
  }

  retval= collect_index_to_skip(reader, skipped_indexes, prepared_xids);

end:
  if (reader) delete reader;
  return retval;
}

/**
  @brief init global consensus_empty_event_content
*/
static void init_consensus_empty_event_content(uchar *buf, size_t &buff_real_size, 
  const bool need_checksum)
{
  size_t data_size = 0;
  if (need_checksum) data_size += BINLOG_CHECKSUM_LEN;

  buff_real_size = data_size + LOG_EVENT_HEADER_LEN;

  //write header
  int4store(buf, 0);
  buf[EVENT_TYPE_OFFSET] = binary_log::CONSENSUS_EMPTY_EVENT;
  int4store(buf + SERVER_ID_OFFSET, 0);
  int4store(buf + EVENT_LEN_OFFSET, buff_real_size);
  int4store(buf + LOG_POS_OFFSET, 0);
  int2store(buf + FLAGS_OFFSET, LOG_EVENT_IGNORABLE_F);
  //write body

  //write tailor
  if (need_checksum) {
    uint32_t crc = checksum_crc32(0L, nullptr, 0);
    crc = checksum_crc32(crc, buf, LOG_EVENT_HEADER_LEN);
    int4store(buf + LOG_EVENT_HEADER_LEN, crc);
  }
}


/**
  Reads a local binlog and filter it by sequence number (for polardbx only)

  @param[in] logname Name of input binlog.

  @retval ERROR_STOP An error occurred - the program should terminate.
  @retval OK_CONTINUE No error, the program should continue.
  @retval OK_STOP No error, the binlog has been trucated to given time,
  and the program should terminate.
*/
static Exit_status filter_binlog_by_index(
                  const char* logname,
                  const bool is_end_file,
                  std::set<uint64_t>& skipped_indexes)
{
  char output_file[256]= {0};
  ulong max_event_size = 0;
  FILE *result_file = nullptr;
  const size_t EMPTY_EVENT_DATA_SIZE = 256;
  uchar empty_event_data[EMPTY_EVENT_DATA_SIZE] = {0};
  size_t empty_event_data_size = 0;

  mysql_get_option(NULL, MYSQL_OPT_MAX_ALLOWED_PACKET, &max_event_size);
  Mysqlbinlog_file_reader *reader = new Mysqlbinlog_file_reader(true,
                                                  max_event_size);
  Log_event *ev= NULL;
  my_off_t old_off = 0;

  Exit_status retval= open_file_and_io_cache(logname, reader);
  if (retval != OK_CONTINUE) goto end;

  (void)sprintf(output_file, "%s.new", logname);
  if (!(result_file = my_fopen(output_file, O_WRONLY, MYF(MY_WME))))
  {
    error("Could not create log file '%s'", output_file);
    retval= ERROR_STOP;
    goto end;
  }

  old_off= my_b_tell(reader->get_io_cache());
  reader->set_format_description_event(*glob_description_event);
  ev = reader->read_event_object();
  if (!ev)
  {
    if (reader->get_io_cache()->error)
    {
      error("Could not read entry at offset %llu: "
          "Error in log format or read error.", old_off);

      goto end;
    }
  }
  else if (ev->get_type_code() == binary_log::FORMAT_DESCRIPTION_EVENT)
  {
    // the first log_event must be FORMAT_DESCRIPTION_EVENT
    if (my_fwrite(result_file, (const uchar*) BINLOG_MAGIC,
          BIN_LOG_HEADER_SIZE, MYF(MY_NABP)))
    {
      retval= ERROR_STOP;
      goto end;
    }
    if(my_fwrite(result_file, (uchar*)ev->temp_buf,
          ev->get_event_len(), MYF(MY_NABP)))
    {
      retval= ERROR_STOP;
      goto end;
    }
    delete glob_description_event;
    glob_description_event= (Format_description_log_event*) ev;
    
    init_consensus_empty_event_content(empty_event_data, 
      empty_event_data_size, 
      glob_description_event->common_footer->checksum_alg != binary_log::BINLOG_CHECKSUM_ALG_OFF);
  }
  else
  {
    // binlog file currupted
    retval= ERROR_STOP;
    goto end;
  }

  retval= filter_binlog_by_index_low(skipped_indexes, 
                                     reader, 
                                     is_end_file,
                                     empty_event_data, 
                                     empty_event_data_size, 
                                     result_file);

end:
  if (reader) delete reader;

  if (result_file)
  {
    my_fclose(result_file, MYF(0));
    if (retval != ERROR_STOP) {
      if(my_rename(output_file, logname, MYF(0)))
        error("Could not rename file:%s to %s, errno:%d",
            output_file, logname, errno);
      else
        printf("processing file:%s OK\n", logname);
    } else {
      error("failed to filter_binlog_by_index, pos=%llu\n", old_off);
    }
  }
  return retval;
}


/**
  Reads a local binlog and truncate it to given time or a given index.

  @param[in] logname Name of input binlog.

  @retval ERROR_STOP An error occurred - the program should terminate.
  @retval OK_CONTINUE No error, the program should continue.
  @retval OK_STOP No error, the binlog has been trucated to given time,
  and the program should terminate.
*/
static Exit_status truncate_binlog(const char* logname)
{
  File fd= -1; // open the binlog to truncate
  // IO_CACHE cache,*file= &cache;
  Exit_status retval= OK_CONTINUE;
  Log_event* ev= NULL;
  bool in_group= false;
  bool seen_begin= false;
  uint64_t consensus_start_index = UINT64_MAX, consensus_start_term = UINT64_MAX;
  uint64_t consensus_end_index = UINT64_MAX, consensus_end_term = UINT64_MAX;

  /*
    store the end position of last valid transaction, either a
    COMMIT/XID or DDL
  */
  my_off_t last_trx_end_pos= 0;
  my_off_t file_size= 0;
  my_off_t trx_start_offset = 0;
  bool in_large_trx = false;

  ulong max_event_size = 0;
  mysql_get_option(NULL, MYSQL_OPT_MAX_ALLOWED_PACKET, &max_event_size);
  Mysqlbinlog_file_reader mysqlbinlog_file_reader(true,
                                                  max_event_size);

  Format_description_log_event *fdle = nullptr;
  if (mysqlbinlog_file_reader.open(logname, 0, &fdle)) {
    error("%s", mysqlbinlog_file_reader.get_error_str());
    return ERROR_STOP;
  }

  if ((fd= my_open(logname, O_RDWR, MYF(MY_WME))) < 0)
    return ERROR_STOP;
#if 0
  if (init_io_cache(file, fd, 0, READ_CACHE, BIN_LOG_HEADER_SIZE, 0,
                    MYF(MY_WME | MY_NABP)))
  {
    my_close(fd, MYF(MY_WME));
    return ERROR_STOP;
  }
#endif
  /* determine the binlog version, i.e. the glob_description_event */
  if ((retval= check_header(mysqlbinlog_file_reader.get_io_cache(), &file_size)) != OK_CONTINUE)
    goto end;

  if (!glob_description_event || !glob_description_event->is_valid())
  {
    error("Invalid Format_description log event; could be out of memory.");
    goto err;
  }

  for (;;)
  {
    char llbuff[21];
    // my_off_t old_off= mysqlbinlog_file_reader.position();
    my_off_t old_off= my_b_tell(mysqlbinlog_file_reader.get_io_cache());
    Consensus_log_event *cons_ev = nullptr;

    mysqlbinlog_file_reader.set_format_description_event(*glob_description_event);
    // ev= Log_event::read_log_event(file, glob_description_event, false, 0);
    ev = mysqlbinlog_file_reader.read_event_object();
    if (!ev)
    {
      /*
        if binlog wasn't closed properly ("in use" flag is set) don't complain
        about a corruption, but treat it as EOF and move to the next binlog.
      */
      /*
        Now RDS stream binlog in real time, so it is very likely in_use flag
        is not cleared when upload to OSS, i.e. this flag is almost useless.
      */
      // if (glob_description_event->flags & LOG_EVENT_BINLOG_IN_USE_F)
      //   file->error= 0;

      /* check whether this current corrupt event is the very last one */
      if (mysqlbinlog_file_reader.get_io_cache()->error)
      {
        if (trim_tail_incomplete_trx)
        {
          /* seek back to event beginning */
          my_b_seek(mysqlbinlog_file_reader.get_io_cache(), old_off);

          if (is_tail_invalid_event(mysqlbinlog_file_reader.get_io_cache(),
                                    glob_description_event,
                                    file_size))
            mysqlbinlog_file_reader.get_io_cache()->error= 0;
        }
      }

      if (mysqlbinlog_file_reader.get_io_cache()->error)
      {
        error("Could not read entry at offset %s: "
              "Error in log format or read error.",
              llstr(old_off,llbuff));
        goto err;
      }

      /* force appending a rotate event at end */
      if (force_append_rotate_event)
      {
        if (do_truncate_and_append(fd, logname, my_b_tell(mysqlbinlog_file_reader.get_io_cache())))
        {
          goto err;
        }
        else
        {
          /* we have done our job, end the program */
          retval= OK_CONTINUE;
          goto end;
        }
      }

      // file->error == 0 means EOF, that's OK.
      // if request to trim the last incomplete trx and
      // 1. inside a trx
      // 2. outside a trx and position of the very last event is same as
      //    last_trx_end_pos, which means there is no proper end event(such as
      //    ROTATE, STOP) at the end of binlog
      // we trim at the last_trx_end_pos position and append a rotate event
      if (trim_tail_incomplete_trx &&
          (in_group || last_trx_end_pos == old_off))
      {
        if (do_truncate_and_append(fd, logname, last_trx_end_pos))
        {
          goto err;
        }
        else
        {
          /* we have done our job, end the program */
          retval= OK_CONTINUE;
          goto end;
        }
      }

      if (show_index_info)
      {
        printf("[%lu:%lu, %lu:%lu]\n",
          consensus_start_index, consensus_start_term,
          consensus_end_index, consensus_end_term);
      }

      goto end;
    }
    if (ev->get_type_code() == binary_log::CONSENSUS_LOG_EVENT)
    {
      cons_ev = (Consensus_log_event *)ev;
      if (consensus_start_index == UINT64_MAX && consensus_start_term == UINT64_MAX)
      {
        consensus_start_index = cons_ev->get_index();
        consensus_start_term = cons_ev->get_term();
      }
      consensus_end_index = cons_ev->get_index();
      consensus_end_term = cons_ev->get_term();
      if ((cons_ev->get_flag() & Consensus_log_event_flag::FLAG_LARGE_TRX)) {
        if (!in_large_trx) {
          trx_start_offset = old_off;
          in_large_trx = true;
        }
      } else {
        if (!in_large_trx) trx_start_offset = old_off;
        in_large_trx = false;
      }

      if (truncate_index_from != UINT64_MAX &&
          truncate_index_from == consensus_end_index)
      {
        printf("trunc index from %llu, curr offset %llu, trx offset %llu\n", truncate_index_from, old_off, trx_start_offset);
        if (do_truncate_and_append(fd, logname, trx_start_offset))
        {
          goto err;
        }
        else
        {
          /* we have done our job, end the program */
          retval= OK_CONTINUE;
          goto end;
        }
      }
    }

    /**
       this is the location we should truncate to, and the location should
       not inside a transaction.
    */
    if (!in_group && ((my_time_t) (ev->common_header->when.tv_sec) >= truncate_datetime))
    {
      printf("trunc datetime from %ld, curr offset %llu, trx offset %llu\n", truncate_datetime, old_off, trx_start_offset);
      if (do_truncate_and_append(fd, logname, trx_start_offset))
      {
        goto err;
      }
      else
      {
        /* we have done our job, end the program */
        retval= OK_CONTINUE;
        goto end;
      }
    }

    if (!in_group)
    {
      if (starts_group(ev))
        in_group= true;
    }
    else
    {
      if (ends_group(ev))
      {
        last_trx_end_pos= my_b_tell(mysqlbinlog_file_reader.get_io_cache());
        in_group= false;
        seen_begin= false;
      }
    }

    /*
      a fixup for DDL query
      A DDL is a QUERY event which is not profixed with a BEGIN QUERY
     */
    if (!seen_begin && ev->get_type_code() == binary_log::QUERY_EVENT)
    {
      if (starts_group(ev))
      {
        seen_begin= true;
      }
      /* DDL, a query neither BEGIN nor COMMIT */
      else if (!ends_group(ev))
      {
        in_group= false;
        last_trx_end_pos= my_b_tell(mysqlbinlog_file_reader.get_io_cache());
      }
    }

    /**
      Process with Format_description_log_event, if found one.
      Assign to glob_description_event, and transfer the responsibility
      for destroying the event to global_description_event.
    */
    if (ev->get_type_code() == binary_log::FORMAT_DESCRIPTION_EVENT)
    {
      delete glob_description_event;
      glob_description_event= (Format_description_log_event*) ev;
    }
    else
    {
      /* for other event, free it, cause we only interest in the time
         of a event, which has been used before. */
      delete ev;
    }
    ev= NULL; /* mark as deleted */
  }

err:
  retval= ERROR_STOP;

end:
  /* free event if any */
  if (ev)
    delete ev;

   mysqlbinlog_file_reader.close();
#if 0
  if (end_io_cache(file))
    retval= ERROR_STOP;
#endif
  if (fd >= 0)
    my_close(fd, MYF(MY_WME));

  return retval;
}


/**
   GTID cleanup destroys objects and reset their pointer.
   Function is reentrant.
*/
inline void gtid_client_cleanup()
{
  delete global_sid_lock;
  delete global_sid_map;
  delete gtid_set_excluded;
  delete gtid_set_included;
  global_sid_lock= NULL;
  global_sid_map= NULL;
  gtid_set_excluded= NULL;
  gtid_set_included= NULL;
}

/**
   GTID initialization.

   @return true if allocation does not succeed
           false if OK
*/
inline bool gtid_client_init()
{
  bool res=
    (!(global_sid_lock= new Checkable_rwlock) ||
     !(global_sid_map= new Sid_map(global_sid_lock)) ||
     !(gtid_set_excluded= new Gtid_set(global_sid_map)) ||
     !(gtid_set_included= new Gtid_set(global_sid_map)));
  if (res)
  {
    gtid_client_cleanup();
  }
  return res;
}


int main(int argc, char **argv)
{
  Exit_status retval= OK_CONTINUE;

  MY_INIT(argv[0]);
  DBUG_ENTER("main");
  DBUG_PROCESS(argv[0]);
  std::set<uint64_t> skipped_indexes;

  my_init_time(); // for time functions

  parse_args(&argc, &argv);

  if (!argc)
  {
    usage();
    my_end(0);
    exit(1);
  }

  if (gtid_client_init())
  {
    error("Could not initialize GTID structures.");
    exit(1);
  }

  /* force-append-rotate-event conflicts with other options */
  if (force_append_rotate_event &&
      (truncate_datetime_str != NULL || trim_tail_incomplete_trx ))
  {
    error("--force-append-rotate-event conflicts with --truncate-datetime and "
          "--trim-tail-incomplete-trx.");
    exit(1);
  }
  if (truncate_index_from != UINT64_MAX && truncate_datetime_str != NULL)
  {
    error("--truncate_index_from conflicts with --truncate-datetime.");
    exit(1);
  }
  if (show_index_info &&
      (truncate_datetime_str != NULL || truncate_index_from != UINT64_MAX || trim_tail_incomplete_trx))
  {
    error("--show-index-info conflicts with --truncate-datetime and --truncate-index-from and "
          "--trim-tail-incomplete-trx.");
    exit(1);
  }

  if (truncate_from_seq_num != UINT64_MAX &&
      truncate_point_peek_backward != UINT64_MAX &&
      truncate_point_peek_forward != UINT64_MAX)
  {
    int argc_tmp= argc;
    char **argv_tmp= argv;
    MultiValueMap<std::string, uint64_t> prepared_xids;

    while (--argc >= 0)
    {
      printf("collecting %s, "
          "get truncate_from_seq_num:%lu, "
          "truncate_point_peek_backward:%lu, "
          "truncate_point_peek_forward:%lu.\n",
          *argv,
          truncate_from_seq_num,
          truncate_point_peek_backward,
          truncate_point_peek_forward);

      if ((retval= collecting(*argv++, skipped_indexes, prepared_xids)) != OK_CONTINUE)
        break;
    }
    if (retval != ERROR_STOP)
    {
      //all prepared_xids need skipped
      if (prepared_xids.total_value_count() > 0)
        printf("totally move %lu prepared indexes into skipped indexes\n",
              prepared_xids.total_value_count());
      prepared_xids.for_each_all_values([&](const uint64_t &prepared_index) {
        skipped_indexes.insert(prepared_index);
      });

      printf("totally skipped %lu consensus index\n", skipped_indexes.size());
      argc= argc_tmp;
      argv= argv_tmp;
      while (--argc >= 0)
      {
        const bool is_end_file = (argc == 0);
        printf("filtering %s, "
            "get truncate_from_seq_num:%lu, "
            "truncate_point_peek_backward:%lu, "
            "truncate_point_peek_forward:%lu.\n",
            *argv,
            truncate_from_seq_num,
            truncate_point_peek_backward,
            truncate_point_peek_forward);

        if ((retval= filter_binlog_by_index(*argv++, is_end_file, skipped_indexes)) != OK_CONTINUE)
          break;
      }
    }
  }
  else
  {
    while (--argc >= 0)
    {
      if ((retval= truncate_binlog(*argv++)) != OK_CONTINUE)
        break;
    }
  }
  delete glob_description_event;

  /* We cannot free DBUG, it is used in global destructors after exit(). */
  my_end(MY_DONT_FREE_DBUG);

  gtid_client_cleanup();

  exit(retval == ERROR_STOP ? 1 : 0);
  /* Keep compilers happy. */
  DBUG_RETURN(retval == ERROR_STOP ? 1 : 0);
}

#ifndef MYSQL_SERVER
/*
  Mysqlbinlogtailer should not use the function print.
  Following code will override the virtual function ::print and
  do some defense.
*/
void Transaction_payload_log_event::print(FILE *,
                                          PRINT_EVENT_INFO *info) const {
  DBUG_TRACE;

  IO_CACHE *const head = &info->head_cache;
  if (!info->short_form) {
    std::ostringstream oss;
    oss << "\tTransaction_Payload\t" << to_string() << std::endl;
    oss << "# Start of compressed events!" << std::endl;
    print_header(head, info, false);
    my_b_printf(head, "%s", oss.str().c_str());

    my_b_printf(head, "# End of compressed events!\n");
  }
}
#endif
