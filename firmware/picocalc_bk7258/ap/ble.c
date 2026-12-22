/* Custom service 72580001-e153-4bb2-af13-526f626f4d6e.
 * Link is a local bench interface: no passwords, audio or provisioning. */
#include "board.h"
#include <common/bk_include.h>
#include <components/bluetooth/bk_dm_gatt_common.h>
#include <components/bluetooth/bk_dm_gatts.h>
#include <components/bluetooth/bk_dm_gap_ble.h>
#include <stdatomic.h>
#include <string.h>

#define TYPE16(x) {.len=BK_UUID_LEN_16,.uuid={.uuid16=(x)}}
#define RM_UUID(i) {.len=BK_UUID_LEN_128,.uuid={.uuid128={0x6e,0x4d,0x6f,0x62,0x6f,0x52,0x13,0xaf,0xb2,0x4b,0x53,0xe1,(i),0x00,0x58,0x72}}}
static uint8_t status[12],led;
static const bk_gatts_attr_db_t db[]={
    {.att_desc={.attr_type=TYPE16(BK_GATT_UUID_PRI_SERVICE),.attr_content=RM_UUID(1)}},
    {.att_desc={.attr_type=TYPE16(BK_GATT_UUID_CHAR_DECLARE),.attr_content=RM_UUID(2),
        .value={.attr_max_len=12,.attr_len=12,.attr_value=status},
        .prop=BK_GATT_CHAR_PROP_BIT_READ,.perm=BK_GATT_PERM_READ},
        .attr_control={.auto_rsp=BK_GATT_RSP_BY_APP}},
    {.att_desc={.attr_type=TYPE16(BK_GATT_UUID_CHAR_DECLARE),.attr_content=RM_UUID(3),
        .value={.attr_max_len=1,.attr_len=1,.attr_value=&led},
        .prop=BK_GATT_CHAR_PROP_BIT_WRITE,.perm=BK_GATT_PERM_WRITE},
        .attr_control={.auto_rsp=BK_GATT_RSP_BY_APP}}
};
static const uint8_t adv[]={2,1,6,13,9,'R','o','b','o','M','o','n',' ','P','i','c','o'};
static const bk_ble_gap_ext_adv_params_t params={
    .type=BK_BLE_GAP_SET_EXT_ADV_PROP_LEGACY_IND,.interval_min=128,.interval_max=160,
    .channel_map=BK_ADV_CHNL_ALL,.filter_policy=ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
    .primary_phy=BK_BLE_GAP_PRI_PHY_1M,.secondary_phy=BK_BLE_GAP_PHY_1M,
    .own_addr_type=BLE_ADDR_TYPE_PUBLIC
};
static const bk_ble_gap_ext_adv_t adv_start={.instance=0};
static const uint8_t instance=0;
static bk_gatt_if_t server;
static uint16_t handles[3];
static bk_bd_addr_t peer;
enum { OFF, REGISTER, TABLE, SERVICE, PARAMS, DATA, READY, ON, LINK, WAIT, ERROR };
static _Atomic unsigned phase;
static _Atomic bool wanted;
static bool initialized;
static uint32_t began;
static int32_t gatts(bk_gatts_cb_event_t event,bk_gatt_if_t iface,bk_ble_gatts_cb_param_t *p)
{
    if (!p) return 0;
    bk_gatt_rsp_t rsp={0};
    switch(event) {
    case BK_GATTS_REG_EVT:
        server=p->reg.gatt_if;
        phase=p->reg.status?ERROR:TABLE;
        break;
    case BK_GATTS_CREAT_ATTR_TAB_EVT:
        if (p->add_attr_tab.status || p->add_attr_tab.num_handle!=3 || !p->add_attr_tab.handles) phase=ERROR;
        else { memcpy(handles,p->add_attr_tab.handles,sizeof handles); phase=SERVICE; }
        break;
    case BK_GATTS_START_EVT: phase=p->start.status?ERROR:PARAMS; break;
    case BK_GATTS_CONNECT_EVT:
        memcpy(peer,p->connect.remote_bda,sizeof peer); phase=LINK;
        pc_log("BLE / CONNECTED"); break;
    case BK_GATTS_DISCONNECT_EVT: phase=READY; pc_log("BLE / DISCONNECTED"); break;
    case BK_GATTS_READ_EVT: {
        unsigned offset=p->read.offset;
        unsigned code=BK_GATT_INVALID_HANDLE;
        rsp.attr_value.handle=p->read.handle;
        if (wanted && p->read.handle==handles[1]) {
            code=BK_GATT_INVALID_OFFSET;
            if (offset<=sizeof status) {
                rm_status_packet(status);
                rsp.attr_value.offset=offset;
                rsp.attr_value.value=status+offset;
                rsp.attr_value.len=sizeof status-offset;
                code=BK_GATT_OK;
            }
        }
        if (p->read.need_rsp) bk_ble_gatts_send_response(iface,p->read.conn_id,p->read.trans_id,code,&rsp);
        break;
    }
    case BK_GATTS_WRITE_EVT: {
        unsigned code=BK_GATT_WRITE_NOT_PERMIT;
        rsp.attr_value.handle=p->write.handle;
        if (wanted && p->write.handle==handles[2] && !p->write.is_prep && !p->write.offset) {
            code=BK_GATT_INVALID_ATTR_LEN;
            if (p->write.len==1 && p->write.value && p->write.value[0]<2) {
                led=p->write.value[0]; rm_led(led!=0); code=BK_GATT_OK;
            }
        }
        if (p->write.need_rsp) bk_ble_gatts_send_response(iface,p->write.conn_id,p->write.trans_id,code,&rsp);
        break;
    }
    default: break;
    }
    return 0;
}
static void gap(bk_ble_gap_cb_event_t event,bk_ble_gap_cb_param_t *p)
{
    if (!p) return;
    switch(event) {
    case BK_BLE_GAP_EXT_ADV_PARAMS_SET_COMPLETE_EVT: phase=p->adv_params_set.status?ERROR:DATA; break;
    case BK_BLE_GAP_EXT_ADV_DATA_RAW_SET_COMPLETE_EVT:
    case BK_BLE_GAP_EXT_ADV_DATA_SET_COMPLETE_EVT:
    case BK_BLE_GAP_ADV_DATA_RAW_SET_COMPLETE_EVT: phase=p->adv_data_raw_set.status?ERROR:READY; break;
    case BK_BLE_GAP_EXT_ADV_START_COMPLETE_EVT:
        if (phase!=LINK) phase=p->adv_start.status?ERROR:ON;
        if (!p->adv_start.status) pc_log("BLE / ADVERTISING RoboMon Pico");
        break;
    case BK_BLE_GAP_EXT_ADV_STOP_COMPLETE_EVT:
        if (phase!=LINK) phase=p->adv_stop.status?ERROR:READY;
        break;
    default: break;
    }
}
void rm_ble_init(void) { phase=OFF; }
int rm_ble_toggle(void)
{
    if (phase==ERROR) return PC_IO;
    wanted=!wanted;
    if (phase==OFF && wanted) phase=REGISTER;
    return 0;
}
unsigned rm_ble_state(void)
{
    unsigned x=phase;
    return x==ERROR?4:x==LINK?3:x==ON?2:wanted?1:0;
}
void rm_ble_poll(void)
{
    unsigned x=phase;
    if (x==WAIT) {
        if (pc_now()-began>7000) phase=ERROR;
        return;
    }
    if (x==ERROR) {
        if (wanted) pc_log("BLE / INIT ERROR - RESET");
        wanted=false; return;
    }
    if (x==OFF || (x==READY && !wanted) || ((x==ON || x==LINK) && wanted)) return;
    int e=0;
    began=pc_now();
    phase=WAIT;
    switch(x) {
    case REGISTER:
        if (!initialized) {
            e=bk_ble_gap_register_callback(gap);
            if (!e) e=bk_ble_gatts_register_callback(gatts);
            initialized=!e;
        }
        if (!e) e=bk_ble_gatts_app_register(0);
        break;
    case TABLE: e=bk_ble_gatts_create_attr_tab(db,server,3,8); break;
    case SERVICE: e=bk_ble_gatts_start_service(handles[0]); break;
    case PARAMS:
        e=bk_ble_gap_set_device_name("RoboMon Pico");
        if (!e) e=bk_ble_gap_set_adv_params(0,&params);
        break;
    case DATA: e=bk_ble_gap_set_adv_data_raw(0,sizeof adv,adv); break;
    case READY: e=bk_ble_gap_adv_start(1,&adv_start); break;
    case ON: e=bk_ble_gap_adv_stop(1,&instance); break;
    case LINK: e=bk_ble_gap_disconnect(peer); break;
    default: e=PC_INVALID;
    }
    if (e) phase=ERROR;
}
