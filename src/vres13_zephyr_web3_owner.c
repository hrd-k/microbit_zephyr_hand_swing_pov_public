#include "vres13_zephyr_web3_owner.h"
#include "vres13_animation_controller.h"
#include "vres13_console_tx.h"
#include "vres13_dynamic_face_owner_logic.h"
#include "vres13_web2_protocol.h"
#include "vres13_web2_rx_ring.h"
#include "vres13_web3_protocol.h"
#include "vres13_zephyr_display_owner.h"
#if defined(M6_VRES13_WEB5_PERSISTENCE)
#include "vres13_zephyr_content_store.h"
#endif
#include <string.h>
#include <zephyr/console/console.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>
#define printk(...) VRES13_PRINTK(__VA_ARGS__)
#define WEB3_STACK_SIZE 4096
#define WEB3_PRIORITY 8
#define CONSOLE_NODE DT_CHOSEN(zephyr_console)
static const struct device *const uart = DEVICE_DT_GET(CONSOLE_NODE);
static struct vres13_publication_state *publication;
static struct vres13_animation_controller controller;
static struct vres13_web2_rx_ring ring;
static struct vres13_web3_upload upload, accepted;
static char line[VRES13_WEB2_LINE_MAX + 1U];
static uint32_t last_sequence, accepted_sequence, accepted_publication;
static uint32_t observed_rejected;
static uint8_t accepted_protocol_version;
static int64_t upload_started_ms;
static bool accepted_pending, accepted_submitted, started;
#if defined(M6_VRES13_WEB5_PERSISTENCE)
static struct vres13_web3_upload save_upload;
static uint32_t store_generation, save_sequence;
static uint8_t save_protocol;
static bool save_pending;
K_SEM_DEFINE(save_wakeup, 0, 1);
K_MUTEX_DEFINE(save_lock);
static bool save_is_pending(void) {
  bool pending;
  k_mutex_lock(&save_lock,K_FOREVER); pending=save_pending; k_mutex_unlock(&save_lock);
  return pending;
}
static void save_thread(void *a,void *b,void *c) {
  ARG_UNUSED(a); ARG_UNUSED(b); ARG_UNUSED(c);
  for (;;) {
    k_sem_take(&save_wakeup,K_FOREVER);
    struct vres13_web3_upload request;
    uint32_t sequence;
    uint8_t protocol;
    k_mutex_lock(&save_lock,K_FOREVER);
    if (!save_pending) { k_mutex_unlock(&save_lock); continue; }
    request=save_upload; sequence=save_sequence; protocol=save_protocol;
    k_mutex_unlock(&save_lock);
    enum vres13_store_status s=vres13_zephyr_content_store_save(&request,&store_generation);
    if (s==VRES13_STORE_OK) printk("@V%u,%u,ACK,SAVED,%u\n",protocol,sequence,store_generation);
    else printk("@V%u,%u,NACK,SAVE\n",protocol,sequence);
    k_mutex_lock(&save_lock,K_FOREVER); save_pending=false; k_mutex_unlock(&save_lock);
  }
}
K_THREAD_DEFINE(vres13_web5_save_thread_id,2048,save_thread,NULL,NULL,NULL,10,0,0);
#endif
static struct vres13_identity accepted_candidate;
static struct vres13_dynamic_face_blank_retry blank_retry;
K_SEM_DEFINE(wakeup, 0, 1);
K_SEM_DEFINE(start_sem, 0, 1);
extern struct k_sem compiler_wakeup;

static void nack(uint32_t seq, const char *why) {
  printk("@V3,%u,NACK,%s\n", seq, why);
}
static void accepted_nack(const char *why) {
  printk("@V%u,%u,NACK,%s\n", accepted_protocol_version, accepted_sequence,
         why);
}
static void accept_v2(const struct vres13_web2_frame *f) {
  struct vres13_publication_controller_snapshot s;
  if (f->sequence <= last_sequence) {
    printk("@V2,%u,NACK,STALE\n", f->sequence);
    return;
  }
  last_sequence = f->sequence;
  if (upload.open || accepted_pending || controller.pending_valid
#if defined(M6_VRES13_WEB5_PERSISTENCE)
      || save_is_pending()
#endif
      ) {
    printk("@V2,%u,NACK,BUSY\n", f->sequence);
    return;
  }
  vres13_publication_get_controller_snapshot(publication, &s);
  if (s.failed_closed) {
    printk("@V2,%u,NACK,FAULT\n", f->sequence);
    return;
  }
  vres13_web3_upload_reset(&accepted);
  accepted.open = true;
  accepted.sequence = f->sequence;
  accepted.count = 1;
  accepted.hold = 1;
  accepted.received = 1;
  memcpy(accepted.frames[0], f->columns, sizeof(f->columns));
  accepted_sequence = f->sequence;
  accepted_protocol_version = 2U;
  accepted_pending = true;
  accepted_submitted = false;
  accepted_publication = controller.publication_sequence;
  printk("@V2,%u,ACK,RECEIVED\n", f->sequence);
  k_sem_give(&wakeup);
}
static void accept_v3(const char *text, size_t used) {
  struct vres13_web3_record r;
  enum vres13_web3_parse_status ps = vres13_web3_parse_line(text, used, &r);
  if (ps != VRES13_WEB3_PARSE_OK) {
    nack(r.sequence, vres13_web3_parse_status_string(ps));
    return;
  }
  if (r.command == VRES13_WEB3_BEGIN) {
    if (r.sequence <= last_sequence) {
      nack(r.sequence, "STALE");
      return;
    }
    if (upload.open || accepted_pending || controller.pending_valid
#if defined(M6_VRES13_WEB5_PERSISTENCE)
        || save_is_pending()
#endif
        ) {
      nack(r.sequence, "BUSY");
      return;
    }
    last_sequence = r.sequence;
    ps = vres13_web3_upload_apply(&upload, &r);
    if (ps == VRES13_WEB3_PARSE_OK) {
      upload_started_ms = k_uptime_get();
      printk("@V3,%u,ACK,BEGIN,%u,%u\n", r.sequence, r.count, r.hold);
    } else
      nack(r.sequence, vres13_web3_parse_status_string(ps));
    return;
  }
  ps = vres13_web3_upload_apply(&upload, &r);
  if (ps != VRES13_WEB3_PARSE_OK) {
    nack(r.sequence, vres13_web3_parse_status_string(ps));
    vres13_web3_upload_reset(&upload);
    return;
  }
  if (r.command == VRES13_WEB3_FRAME) {
    printk("@V3,%u,ACK,FRAME,%u\n", r.sequence, r.index);
    return;
  }
  accepted = upload;
  accepted_sequence = r.sequence;
  accepted_protocol_version = 3U;
  accepted_pending = true;
  accepted_submitted = false;
  accepted_publication = controller.publication_sequence;
  vres13_web3_upload_reset(&upload);
  printk("@V3,%u,ACK,RECEIVED,%u,%u\n", r.sequence, accepted.count,
         accepted.hold);
  k_sem_give(&wakeup);
}
static void process_line(size_t used) {
  if (used == sizeof("@V2,0,HELLO") - 1U &&
      !memcmp(line, "@V2,0,HELLO", used)) {
    last_sequence = 0;
    printk("@V2,0,ACK,READY,WEB3_ANIM,112\n");
    return;
  }
  if (used >= 4 && !memcmp(line, "@V2", 3)) {
    struct vres13_web2_frame f;
    enum vres13_web2_parse_status ps = vres13_web2_parse_line(line, used, &f);
    if (ps == VRES13_WEB2_PARSE_OK)
      accept_v2(&f);
    else
      printk("@V2,%u,NACK,%s\n", f.sequence,
             vres13_web2_parse_status_string(ps));
    return;
  }
  accept_v3(line, used);
}
static void drive(void) {
  struct vres13_publication_controller_snapshot s;
  enum vres13_animation_status st;
  if (upload.open &&
      k_uptime_get() - upload_started_ms > VRES13_WEB3_UPLOAD_TIMEOUT_MS) {
    nack(upload.sequence, "TIMEOUT");
    vres13_web3_upload_reset(&upload);
  }
  vres13_publication_get_controller_snapshot(publication, &s);
#if defined(M6_VRES13_WEB5_PERSISTENCE)
  if (controller.configured && !controller.published_valid &&
      !controller.pending_valid && s.running && s.synchronized && s.sync_ok) {
    st=vres13_animation_bootstrap(&controller,publication,s.accepted_sync_epoch);
    if (st==VRES13_ANIM_REQUESTED) k_sem_give(&compiler_wakeup);
    else if (st!=VRES13_ANIM_SYNC_CHANGED && st!=VRES13_ANIM_RECOVERY)
      vres13_publication_fail_closed(publication);
  }
#endif
  {
    struct vres13_compiler_diagnostics d;
    vres13_runtime_get_diagnostics(&publication->runtime, &d);
    if (accepted_submitted && controller.pending_valid &&
        vres13_identity_equal(&controller.pending, &accepted_candidate) &&
        d.rejected != observed_rejected) {
      accepted_nack("COMPILE");
      accepted_pending = false;
      vres13_publication_fail_closed(publication);
    }
    observed_rejected = d.rejected;
  }
  for (;;) {
    st = vres13_animation_update(&controller, publication);
    if (st == VRES13_ANIM_REQUESTED) {
      k_sem_give(&compiler_wakeup);
      break;
    }
    if (st == VRES13_ANIM_RECOVERY) {
      vres13_publication_get_controller_snapshot(publication, &s);
      if (!s.running || !s.synchronized || !s.sync_ok)
        break;
      st = vres13_animation_resume(&controller, publication,
                                   s.accepted_sync_epoch);
      if (st == VRES13_ANIM_REQUESTED)
        k_sem_give(&compiler_wakeup);
      break;
    }
    if (st == VRES13_ANIM_NO_CHANGE || st == VRES13_ANIM_FAULT ||
        st == VRES13_ANIM_EXHAUSTED)
      break;
  }
  /* Recovery and any already-admitted old frame are resolved before a new
   * replacement is submitted.  The request remains bounded by the existing
   * single accepted workspace and BUSY exclusion. */
  vres13_publication_get_controller_snapshot(publication, &s);
  if (accepted_pending && accepted_submitted && !controller.pending_valid &&
      (!controller.published_valid ||
       !vres13_identity_equal(&controller.published, &accepted_candidate)))
    accepted_submitted = false;
  if (accepted_pending && !accepted_submitted && !controller.pending_valid &&
      s.running && s.synchronized && s.sync_ok) {
    st = vres13_animation_replace(&controller, publication, &accepted,
                                  s.accepted_sync_epoch);
    if (st == VRES13_ANIM_REQUESTED) {
      accepted_candidate = controller.pending;
      accepted_submitted = true;
      accepted_publication = controller.publication_sequence;
      k_sem_give(&compiler_wakeup);
    } else if (st != VRES13_ANIM_RECOVERY && st != VRES13_ANIM_SYNC_CHANGED) {
      accepted_nack(st == VRES13_ANIM_EXHAUSTED ? "CAPACITY" : "FAULT");
      accepted_pending = false;
    }
  }
  if (accepted_pending && accepted_submitted &&
      vres13_animation_published_request(&controller, &accepted_candidate,
                                         accepted_publication)) {
    if (accepted_protocol_version == 2U)
      printk("@V2,%u,ACK,PUBLISHED,%u\n", accepted_sequence,
             controller.publication_sequence);
    else
      printk("@V3,%u,ACK,PUBLISHED,%u,0\n", accepted_sequence,
             controller.publication_sequence);
#if defined(M6_VRES13_WEB5_PERSISTENCE)
    k_mutex_lock(&save_lock,K_FOREVER);
    save_upload=accepted; save_sequence=accepted_sequence;
    save_protocol=accepted_protocol_version; save_pending=true;
    k_mutex_unlock(&save_lock);
    k_sem_give(&save_wakeup);
#endif
    accepted_pending = false;
    accepted_submitted = false;
  }
	if (controller.pending_valid) {
		vres13_publication_get_controller_snapshot(publication, &s);
		enum vres13_dynamic_face_blank_action a =
			vres13_dynamic_face_blank_next(&blank_retry, &controller.pending, &s);
		if (a == VRES13_DYNAMIC_FACE_BLANK_ATTEMPT) {
			struct vres13_display_blank_bridge_result b =
				vres13_zephyr_display_owner_blank_qualified(publication);
			enum vres13_dynamic_face_blank_outcome outcome =
				vres13_dynamic_face_blank_classify(b.begin_status, b.driver_attempted,
					b.driver_result, b.complete_status, b.blank_record_valid,
					b.blank_policy_valid);
			vres13_dynamic_face_blank_result(&blank_retry, outcome);
		} else if (a == VRES13_DYNAMIC_FACE_BLANK_FAULT) {
			vres13_publication_fail_closed(publication);
		}
	}
}
static void thread(void *a, void *b, void *c) {
  size_t used = 0;
  bool overflow = false;
  ARG_UNUSED(a);
  ARG_UNUSED(b);
  ARG_UNUSED(c);
  k_sem_take(&start_sem, K_FOREVER);
  for (;;) {
    struct vres13_web2_rx_entry e;
    while (vres13_web2_rx_ring_get(&ring, &e)) {
      if (e.byte == '\n') {
        if (overflow)
          nack(0, "OVERSIZE");
        else
          process_line(used);
        used = 0;
        overflow = false;
      } else if (e.byte != '\r') {
        if (used < VRES13_WEB2_LINE_MAX)
          line[used++] = (char)e.byte;
        else
          overflow = true;
      }
    }
    drive();
    k_sem_take(&wakeup, K_MSEC(250));
  }
}
static void isr(const struct device *d, void *u) {
  uint8_t ch;
  ARG_UNUSED(u);
  if (uart_irq_update(d) < 0)
    return;
  while (uart_irq_rx_ready(d) > 0 && uart_fifo_read(d, &ch, 1) == 1)
    (void)vres13_web2_rx_ring_put_isr(&ring, ch);
  k_sem_give(&wakeup);
}
K_THREAD_DEFINE(vres13_web3_thread_id, WEB3_STACK_SIZE, thread, NULL, NULL,
                NULL, WEB3_PRIORITY, 0, 0);
bool vres13_zephyr_web3_owner_start(struct vres13_publication_state *p,
                                    uint64_t instance) {
  if (started || !p || !instance || !device_is_ready(uart))
    return false;
  publication = p;
  vres13_animation_init(&controller, instance);
#if defined(M6_VRES13_WEB5_PERSISTENCE)
  if (!vres13_zephyr_content_store_init()) return false;
  {
    struct vres13_web3_upload restored;
    enum vres13_store_status ss=vres13_zephyr_content_store_load(&restored,&store_generation);
    if (ss==VRES13_STORE_OK) {
      if (!vres13_animation_configure(&controller,&restored)) return false;
      printk("# WEB5_RESTORE status=VALID generation=%u frames=%u hold=%u\n",store_generation,restored.count,restored.hold);
    } else {
      printk("# WEB5_RESTORE status=EMPTY_OR_INVALID code=%d\n",ss);
    }
  }
#endif
  vres13_web2_rx_ring_init(&ring);
  if (uart_irq_callback_user_data_set(uart, isr, NULL))
    return false;
  started = true;
  uart_irq_rx_enable(uart);
  uart_irq_err_enable(uart);
  printk(
      "# WEB3_READY frames_max=4 hold=1..255 timeout_ms=10000 line_max=112\n");
  printk("@V2,0,ACK,READY,WEB3_ANIM,112\n");
  k_sem_give(&start_sem);
  return true;
}
void vres13_zephyr_web3_owner_notify(void) {
  if (started)
    k_sem_give(&wakeup);
}
