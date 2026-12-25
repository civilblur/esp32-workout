/** Runs a `.dc.html` mockup's script, so a port can be compared with what the mockup draws. */
export function evalMockup(html: string, props: Record<string, unknown>): Record<string, unknown> {
  const script = /<script type="text\/x-dc"[^>]*>([\s\S]*?)<\/script>/.exec(html)![1]!;
  class DCLogic {
    props = props;
  }
  const Component = new Function('DCLogic', `${script}\nreturn Component;`)(DCLogic) as new () => {
    renderVals: () => Record<string, unknown>;
  };
  return new Component().renderVals();
}
